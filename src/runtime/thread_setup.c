#include "thread_setup.h"
#include <sched.h>
#include <stdio.h>
#include <string.h>
static void report(pthread_t t,const char *name) {
    int policy;struct sched_param s;
    int e=pthread_getschedparam(t,&policy,&s);
    if(e)fprintf(stderr,"Scheduling %s: query failed: %s\n",name,strerror(e));
    else fprintf(stderr,"Scheduling %s: actual_policy=%d actual_priority=%d (RR=%d)\n",name,policy,s.sched_priority,SCHED_RR);
}
int monitored_thread_create(pthread_t *t,void *(*fn)(void *),void *arg,
                            const char *name,int priority,bool rt,bool require) {
    int e=0;
    if(rt) {
        pthread_attr_t attr;e=pthread_attr_init(&attr);if(e)return e;
        struct sched_param p={.sched_priority=priority};
        if(!(e=pthread_attr_setinheritsched(&attr,PTHREAD_EXPLICIT_SCHED)) &&
           !(e=pthread_attr_setschedpolicy(&attr,SCHED_RR)) &&
           !(e=pthread_attr_setschedparam(&attr,&p))) e=pthread_create(t,&attr,fn,arg);
        pthread_attr_destroy(&attr);
        if(!e) {report(*t,name);return 0;}
        fprintf(stderr,"Scheduling %s: requested RR priority=%d unavailable: %s\n",name,priority,strerror(e));
        if(require)return e;
        fprintf(stderr,"Scheduling %s: EXPLICIT FALLBACK to inherited scheduling; no priority guarantee\n",name);
    }
    e=pthread_create(t,NULL,fn,arg);if(!e)report(*t,name);return e;
}
