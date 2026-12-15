#ifndef THREAD_SETUP_H
#define THREAD_SETUP_H
#include <pthread.h>
#include <stdbool.h>
int monitored_thread_create(pthread_t *,void *(*)(void *),void *,const char *,int,bool,bool);
#endif
