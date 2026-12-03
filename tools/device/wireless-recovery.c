#define _GNU_SOURCE
#include "system_update.h"
#include "packages.h"
#include "library.h"
#include "version.h"
#include "lumen_http.h"
#include "recovery_release.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile sig_atomic_t running_child;
static void forward_signal(int sig) {
    if(running_child>0)kill(running_child,sig);
}
static int fetch_package(int fd,const char *archive) {
    char actual[65];
    LumenHttpResult received=lumen_http_download_result(
        (LumenHttpRequest){.url=RECOVERY_URL,.redirects=5,.connect_timeout=15,.timeout=600},
        fd,RECOVERY_SIZE);
    int closed=close(fd);
    struct stat status;
    return received==LUMEN_HTTP_OK && !closed && !stat(archive,&status) &&
        status.st_size==RECOVERY_SIZE && package_sha256(archive,actual) && !strcmp(actual,RECOVERY_SHA256);
}
static int start_runtime(const char *binary,const char *starting) {
    char executable[]="/var/tmp/lumen-recovered-XXXXXX";
    int fd=mkstemp(executable);
    if(fd<0)return 0;
    close(fd);
    int ok=package_copy(binary,executable) && !chmod(executable,0700) && atomic_write(starting,"1",1);
    if(ok) {
        struct sigaction action={.sa_handler=forward_signal};
        sigemptyset(&action.sa_mask);
        sigaction(SIGTERM,&action,NULL);sigaction(SIGINT,&action,NULL);sigaction(SIGHUP,&action,NULL);
        pid_t child=fork();
        if(child==0) {
            execl(executable,executable,(char *)NULL);
            _exit(127);
        }
        if(child>0) {
            running_child=child;
            int state;pid_t done;
            do {done=waitpid(child,&state,0);} while(done<0 && errno==EINTR);
            running_child=0;
            ok=done==child && WIFEXITED(state) && WEXITSTATUS(state)==0;
        } else ok=0;
    }
    unlink(executable);
    return ok;
}
static const char recovery_package[]="/mnt/us/lumen/.update/recovery-package";
static const char recovery_helper[]="/mnt/us/lumen/.update/recovery-installer";
static const char recovery_ready[]="/mnt/us/lumen/.update/recovery-ready";
static const char recovery_starting[]="/mnt/us/lumen/.update/system-starting";

static int publish_launcher(void) {
    return atomic_write("/mnt/us/lumen/launch.sh",recovery_launcher,sizeof(recovery_launcher));
}
static int stage_recovery_helper(const char *self) {
    const char *temporary="/mnt/us/lumen/.update/system-installer.new";
    const char *helper="/mnt/us/lumen/.update/system-installer";
    if(package_copy(self,temporary) && !rename(temporary,helper))return 1;
    unlink(temporary);
    unlink("/mnt/us/lumen/.update/system-ready");
    return 0;
}
static int queue_recovery(const char *self,const char *archive) {
    const char *temporary="/mnt/us/lumen/.update/recovery-installer.new";
    if(!package_copy(self,temporary) || rename(temporary,recovery_helper) ||
       rename(archive,recovery_package) || !publish_launcher()) {
        unlink(temporary);
        return 0;
    }
    return atomic_write(recovery_ready,LUMEN_VERSION,strlen(LUMEN_VERSION));
}
static int apply_recovery(const char *self) {
    char actual[65];
    struct stat status;
    if(stat(recovery_package,&status) || status.st_size!=RECOVERY_SIZE ||
       !package_sha256(recovery_package,actual) || strcmp(actual,RECOVERY_SHA256)) {
        fputs("LUMEN recovery: queued update failed verification.\n",stderr);
        return 0;
    }
    if(!system_update_rollback())return 0;
    unlink(recovery_starting);
    if(!publish_launcher() || !system_update_stage(recovery_package,LUMEN_VERSION) ||
       !stage_recovery_helper(self) || !system_update_maintenance() || !system_update_trial()) {
        fprintf(stderr,"LUMEN recovery: installation failed. %s\n",system_update_stage_error());
        system_update_rollback();
        return 0;
    }
    if(unlink(recovery_ready))return 0;
    sync();
    unlink(recovery_package);
    unlink(recovery_helper);
    return 1;
}
int main(int argc,char **argv) {
    char *root=realpath("/mnt/us",NULL),data[2048];
    int length=root ? snprintf(data,sizeof(data),"%s/lumen/data",root) : -1;
    free(root);
    if(length<0 || length>=(int)sizeof(data))return 1;
    data_root=data;
    if(argc==2 && !strcmp(argv[1],"--system-rollback"))return !system_update_rollback();
    if(argc==2 && !strcmp(argv[1],"--system-maintenance"))return !system_update_maintenance();
    int prepare=argc==2 && !strcmp(argv[1],"--prepare");
    int apply=argc==2 && !strcmp(argv[1],"--recover-pending");
    if(argc!=1 && !prepare && !apply)return 1;
    const char *previous="/mnt/us/lumen/.update/previous",*binary="/mnt/us/lumen/bin/lumen";
    const char *starting="/mnt/us/lumen/.update/system-starting";
    char archive[]="/mnt/us/lumen/.update/recovery-download-XXXXXX";
    if(!prepare && !apply && access(previous,R_OK))return 1;
    if(!package_mkdirs("/mnt/us/lumen/.update")) {
        fputs("Unable to create the Kindle update directory.\n",stderr);
        return 1;
    }
    int lock=open("/var/tmp/lumen-recovery.lock",O_WRONLY|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);
    if(lock<0 || flock(lock,LOCK_EX|LOCK_NB)) {
        fputs("A recovery operation is already running.\n",stderr);
        return 1;
    }
    if(apply)return !apply_recovery(argv[0]);
    struct statvfs space;
    if(statvfs(data_root,&space) ||
       (unsigned long long)space.f_bavail*space.f_frsize<RECOVERY_SIZE+2ULL*RECOVERY_INSTALLED+16*1024*1024) {
        fputs("Not enough free Kindle storage for recovery.\n",stderr);
        return 1;
    }
    int reservation=mkstemp(archive);
    if(reservation<0){perror("Cannot open recovery download");return 1;}
    setenv("CURL_CA_BUNDLE","/mnt/us/lumen/certs/ca-bundle.pem",0);
    puts("LUMEN recovery: downloading and verifying the stable update");fflush(stdout);
    int ok=fetch_package(reservation,archive);
    if(prepare) {
        if(ok)ok=queue_recovery(argv[0],archive);
        unlink(archive);
        if(!ok) {
            fputs("Could not verify or queue the wireless repair.\n",stderr);
            return 1;
        }
        puts("LUMEN RECOVERY READY. Exit LUMEN and launch it again to install.");
        return 0;
    }
    if(ok)ok=system_update_rollback() && system_update_stage(archive,LUMEN_VERSION);
    unlink(archive);
    if(!ok) {
        fprintf(stderr,"LUMEN recovery: staging failed. %s\n",system_update_stage_error());
        return 1;
    }
    /* Restore the pre-recovery binary before journaling the replacement. */
    if(rename(previous,binary))return 1;
    if(!system_update_maintenance() || !system_update_trial()) {
        system_update_rollback();
        return 1;
    }
    ok=start_runtime(binary,starting);
    if(system_update_trial()) {
        system_update_rollback();
        ok=0;
    }
    unlink(starting);
    return !ok;
}
