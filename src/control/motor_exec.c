#include "motor_stop.h"
#include <spawn.h>
#include <sys/wait.h>
#include <signal.h>
#include <time.h>
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
extern char **environ;
static double seconds(struct timespec t) {return t.tv_sec+t.tv_nsec/1e9;}
static void terminate_child(pid_t pid) {
    (void)kill(pid,SIGKILL);
    while(waitpid(pid,NULL,0)==-1 && errno==EINTR) {}
}
int motor_command_run(unsigned pin,unsigned timeout_ms) {
    /* Fixed program + fixed arguments; NO shell and no user-supplied command. */
    char number[12];snprintf(number,sizeof(number),"%u",pin);
    char *args[]={"gpio-bcm2711","set",number,"op","pn","dl",NULL};
    struct timespec start,now;
    if(clock_gettime(CLOCK_MONOTONIC,&start)) return errno;
    pid_t pid;int e=posix_spawnp(&pid,args[0],NULL,NULL,args,environ);if(e) return e;
    for(;;) {
        int status;pid_t r=waitpid(pid,&status,WNOHANG);
        if(r==pid) return WIFEXITED(status) && WEXITSTATUS(status)==0 ? 0:EIO;
        if(r<0 && errno!=EINTR) {e=errno;terminate_child(pid);return e;}
        if(clock_gettime(CLOCK_MONOTONIC,&now)) {e=errno;terminate_child(pid);return e;}
        if((seconds(now)-seconds(start))*1000>=timeout_ms) {
            terminate_child(pid);return ETIMEDOUT;
        }
        struct timespec delay={0,10000000L};
        if(nanosleep(&delay,NULL)==-1 && errno!=EINTR) {e=errno;terminate_child(pid);return e;}
    }
}
