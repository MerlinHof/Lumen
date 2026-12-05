#define _GNU_SOURCE
#include "../../lumen/system/device_poll.h"
#include <assert.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <time.h>

#include <string.h>
#include "../../lumen/system/network.h"
static struct {time_t status_time;} status_ui;
WifiNetwork wifi_networks[WIFI_LIMIT]={{.ssid="Fixture"}};
int wifi_count=1;
static int hint=-1,join_success=1;
static void device_wifi_status_hint(int connected){hint=connected;}
static int device_wifi_enabled(void){return 1;}
static int device_emulated(void){return 0;}
static void app_process_detach_inherited(void){}
static int64_t extra_millis(void){
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (int64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}
int network_connect(int index,const char *password){(void)index;(void)password;return join_success;}
int network_status(char *ssid,int size){snprintf(ssid,(size_t)size,"%s","Fixture");return 1;}
int network_results(void){return 1;}
int network_scan(void){return 1;}
const char *network_error(void){return "join failed";}
#include "../../lumen/system/ui/network_state.h"

static void pause_ms(unsigned ms) {
    struct timespec delay={.tv_sec=ms/1000,.tv_nsec=(long)(ms%1000)*1000000};
    while(nanosleep(&delay,&delay) && errno==EINTR){}
}
int main(void) {
    DeviceJob none={0,-1}, status={123,4}, power={456,5};
    assert(device_internal_wait(1000,0,0,none,none)==-1);
    assert(device_internal_wait(1000,1150,2600,status,none)==150);
    assert(device_internal_wait(1150,1150,2600,status,none)==0);
    assert(device_internal_wait(1000,1150,2600,status,power)==-1);
    assert(device_internal_wait(2550,2700,2600,status,none)==-1);
    assert(device_internal_wait(1200,1150,1100,status,none)==-1);
    status.fd=-1;
    assert(device_internal_wait(1000,1150,2600,status,none)==20);
    assert(device_ms_until(1005,1300)==295);
    assert(device_ms_until(1350,1300)==0);

    int pipefd[2],exit_gate[2];
    assert(pipe2(pipefd,O_CLOEXEC|O_NONBLOCK)==0);
    assert(pipe(exit_gate)==0);
    pid_t pid=fork();
    assert(pid>=0);
    if(!pid){
        close(pipefd[0]);
        close(exit_gate[1]);
        pause_ms(250);
        int result=19;
        if(write(pipefd[1],&result,sizeof(result))!=sizeof(result))_exit(1);
        char go; /* Prove readiness is not coupled to process exit. */
        if(read(exit_gate[0],&go,1)!=1)_exit(2);
        _exit(0);
    }
    close(pipefd[1]);
    close(exit_gate[0]);
    DeviceJob job={pid,pipefd[0]};
    int result=0;
    assert(!device_job_take(&job,&result,sizeof(result)) && job.fd>=0);
    struct pollfd read_ready={job.fd,POLLIN,0};
    assert(poll(&read_ready,1,1600)==1 && (read_ready.revents&POLLIN));
    assert(device_job_take(&job,&result,sizeof(result)) && result==19 && job.fd==-1);
    assert(job.pid==pid);
    assert(device_internal_wait(1000,0,0,job,none)==20);
    int status_code;
    assert(write(exit_gate[1],"x",1)==1);
    close(exit_gate[1]);
    assert(waitpid(pid,&status_code,0)==pid && WIFEXITED(status_code) && WEXITSTATUS(status_code)==0);
    assert(!device_job_take(&job,&result,sizeof(result)) && job.pid==0);

    assert(pipe2(pipefd,O_CLOEXEC|O_NONBLOCK)==0);
    close(pipefd[1]);
    DeviceJob failed={0,pipefd[0]};
    assert(!device_job_take(&failed,&result,sizeof(result)) && failed.fd==-1);
    wifi_open();
    status_ui.status_time=42;
    assert(wifi_join_start(0,"") && wifi_join.state==1 && hint==-1);
    for(int try=0;try<200 && wifi_join.child>0;try++){pause_ms(5);wifi_join_poll();}
    assert(!wifi_join.child && wifi_join.state==2 && !strcmp(wifi_ui.ssid,"Fixture"));
    assert(hint==1 && !status_ui.status_time && wifi_networks[0].saved);
    join_success=0;hint=-1;status_ui.status_time=42;
    assert(wifi_join_start(0,""));
    for(int try=0;try<200 && wifi_join.child>0;try++){pause_ms(5);wifi_join_poll();}
    assert(!wifi_join.child && wifi_join.state==3 && !strcmp(wifi_join.reason,"join failed"));
    assert(hint==-1 && status_ui.status_time==42);
    wifi_status_changed(0);
    assert(hint==0 && !status_ui.status_time);
    puts("PASS device poll: no worker tick, exact probe deadlines, result before exit, EOF cleanup, observed Wi-Fi join/disable invalidation.");
}
