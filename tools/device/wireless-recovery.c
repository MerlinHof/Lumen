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
int main(int argc,char **argv) {
    char root[2048],data[2048];
    if(!realpath("/mnt/us",root) ||
       snprintf(data,sizeof(data),"%s/lumen/data",root)>=(int)sizeof(data))return 1;
    data_root=data;
    if(argc==2 && !strcmp(argv[1],"--system-rollback"))return !system_update_rollback();
    if(argc==2 && !strcmp(argv[1],"--system-maintenance"))return !system_update_maintenance();
    if(argc!=1)return 1;
    const char *previous="/mnt/us/lumen/.update/previous",*binary="/mnt/us/lumen/bin/lumen";
    const char *starting="/mnt/us/lumen/.update/system-starting";
    char archive[]="/mnt/us/lumen/.update/recovery-download-XXXXXX";
    if(access(previous,R_OK))return 1; /* Run only after File Transfer approved the upload. */
    struct statvfs space;
    if(statvfs(data_root,&space) ||
       (unsigned long long)space.f_bavail*space.f_frsize<RECOVERY_SIZE+2ULL*RECOVERY_INSTALLED+16*1024*1024)
        return 1;
    int reservation=mkstemp(archive);
    if(reservation<0)return 1;
    setenv("CURL_CA_BUNDLE","/mnt/us/lumen/certs/ca-bundle.pem",0);
    puts("LUMEN recovery: downloading and verifying the stable update");fflush(stdout);
    int ok=fetch_package(reservation,archive);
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
