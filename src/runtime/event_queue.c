#include "event_queue.h"
#include <string.h>
int event_queue_init(EventQueue *q) {
    memset(q,0,sizeof(*q));int e=pthread_mutex_init(&q->mutex,NULL);if(e)return e;
    e=pthread_cond_init(&q->not_empty,NULL);if(e){pthread_mutex_destroy(&q->mutex);return e;}
    e=pthread_cond_init(&q->not_full,NULL);if(e){pthread_cond_destroy(&q->not_empty);pthread_mutex_destroy(&q->mutex);}
    return e;
}
static int unlock(EventQueue *q,int r) {return pthread_mutex_unlock(&q->mutex)?-1:r;}
int event_queue_push(EventQueue *q,const Event *e) {
    if(pthread_mutex_lock(&q->mutex))return -1;
    while(q->count==EVENT_QUEUE_CAPACITY && !q->closed)
        if(pthread_cond_wait(&q->not_full,&q->mutex))return unlock(q,-1);
    if(q->closed)return unlock(q,1);
    q->items[q->tail]=*e;q->tail=(q->tail+1)%EVENT_QUEUE_CAPACITY;q->count++;
    if(pthread_cond_signal(&q->not_empty))return unlock(q,-1);
    return unlock(q,0);
}
int event_queue_pop(EventQueue *q,Event *e) {
    if(pthread_mutex_lock(&q->mutex))return -1;
    while(!q->count && !q->closed)
        if(pthread_cond_wait(&q->not_empty,&q->mutex))return unlock(q,-1);
    if(!q->count)return unlock(q,1);
    *e=q->items[q->head];q->head=(q->head+1)%EVENT_QUEUE_CAPACITY;q->count--;
    if(pthread_cond_signal(&q->not_full))return unlock(q,-1);
    return unlock(q,0);
}
int event_queue_close(EventQueue *q) {
    int e=pthread_mutex_lock(&q->mutex);if(e)return e;
    int a=pthread_cond_broadcast(&q->not_empty),b=pthread_cond_broadcast(&q->not_full);
    q->closed=true;e=pthread_mutex_unlock(&q->mutex);return a?a:b?b:e;
}
int event_queue_destroy(EventQueue *q) {
    int a=pthread_cond_destroy(&q->not_empty),b=pthread_cond_destroy(&q->not_full),c=pthread_mutex_destroy(&q->mutex);
    return a?a:b?b:c;
}
