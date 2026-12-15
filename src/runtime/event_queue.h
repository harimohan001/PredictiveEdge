#ifndef EVENT_QUEUE_H
#define EVENT_QUEUE_H
#include <pthread.h>
#include "../prediction/health.h"
#define EVENT_QUEUE_CAPACITY 16
typedef struct {
    bool is_sample;
    size_t number;
    SensorSample sample;
    Assessment assessment;
    const char *reason;
    double decision_elapsed_s, sample_age_ms;
    const char *motor_state;
} Event;
typedef struct {
    Event items[EVENT_QUEUE_CAPACITY];
    unsigned head,tail,count;
    bool closed;
    pthread_mutex_t mutex;
    pthread_cond_t not_empty,not_full;
} EventQueue;
int event_queue_init(EventQueue *);
/* 0 success, 1 closed, -1 failure. */
int event_queue_push(EventQueue *,const Event *);
int event_queue_pop(EventQueue *,Event *);
int event_queue_close(EventQueue *);
int event_queue_destroy(EventQueue *);
#endif
