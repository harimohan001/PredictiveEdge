#ifndef SAMPLE_QUEUE_H
#define SAMPLE_QUEUE_H

#include <stdbool.h>
#include <stddef.h>
#include <pthread.h>
#include "data_types.h"

#define SAMPLE_QUEUE_CAPACITY 4

typedef enum {
    SAMPLE_QUEUE_OK,
    SAMPLE_QUEUE_CLOSED,
    SAMPLE_QUEUE_EMPTY,
    SAMPLE_QUEUE_ERROR
} SampleQueueResult;

typedef struct {
    SensorSample samples[SAMPLE_QUEUE_CAPACITY];
    size_t head;
    size_t tail;
    size_t count;
    bool closed;

    pthread_mutex_t mutex;
    pthread_cond_t not_empty;
    pthread_cond_t not_full;
} SampleQueue;

bool sample_queue_init(SampleQueue *queue);

/* Wait for space, then copy a sample into the queue. */
SampleQueueResult sample_queue_push(
    SampleQueue *queue,
    const SensorSample *sample);

/* Wait for a sample, then copy it out of the queue. */
SampleQueueResult sample_queue_pop(
    SampleQueue *queue,
    SensorSample *sample);

/* Reject new samples and wake waiting threads.
 * Already queued samples can still be read.
 */
SampleQueueResult sample_queue_try_pop(SampleQueue *, SensorSample *);
bool sample_queue_close(SampleQueue *queue);

/* Call only after all users of the queue have stopped. */
bool sample_queue_destroy(SampleQueue *queue);

#endif /* SAMPLE_QUEUE_H */
