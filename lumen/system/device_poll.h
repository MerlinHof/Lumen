#ifndef LUMEN_DEVICE_POLL_H
#define LUMEN_DEVICE_POLL_H
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {pid_t pid;int fd;} DeviceJob;

/* A single worker result fits in PIPE_BUF. Consume it as soon as the pipe
 * becomes readable, even if the child has not finished exiting yet. */
static inline int device_job_take(DeviceJob *job,void *out,size_t size) {
    if(job->pid>0) {
        pid_t done=waitpid(job->pid,NULL,WNOHANG);
        if(done>0 || (done<0 && errno==ECHILD))job->pid=0;
    }
    if(job->fd<0)return 0;
    ssize_t got;
    do got=read(job->fd,out,size);while(got<0 && errno==EINTR);
    if(got<0 && (errno==EAGAIN || errno==EWOULDBLOCK))return 0;
    close(job->fd);job->fd=-1;
    return got==(ssize_t)size;
}
static inline int device_ms_until(int64_t now,int64_t deadline) {
    if(deadline<=now)return 0;
    int64_t remaining=deadline-now;
    return remaining>INT_MAX ? INT_MAX : (int)remaining;
}
static inline int device_internal_wait(int64_t now,int64_t probe_next,int64_t probe_until,
                                       DeviceJob status_job,DeviceJob power_job) {
    int timeout=-1;
    if(!power_job.pid && probe_next<=probe_until && now<=probe_until)
        timeout=device_ms_until(now,probe_next);
    /* There is ordinarily no wait between publishing one result and _exit.
       Allow one bounded reap fallback if the reader wins that tiny race. */
    if((status_job.pid>0 && status_job.fd<0) || (power_job.pid>0 && power_job.fd<0))
        if(timeout<0 || timeout>20)timeout=20;
    return timeout;
}
#endif
