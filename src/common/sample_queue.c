#include "sample_queue.h"

static SampleQueueResult unlock_result(
    SampleQueue *queue,
    SampleQueueResult result)
{
    if (pthread_mutex_unlock(&queue->mutex) != 0) {
        return SAMPLE_QUEUE_ERROR;
    }

    return result;
}

bool sample_queue_init(SampleQueue *queue)
{
    if (queue == NULL) {
        return false;
    }

    queue->head = 0;
    queue->tail = 0;
    queue->count = 0;
    queue->closed = false;

    if (pthread_mutex_init(&queue->mutex, NULL) != 0) {
        return false;
    }

    if (pthread_cond_init(&queue->not_empty, NULL) != 0) {
        pthread_mutex_destroy(&queue->mutex);
        return false;
    }

    if (pthread_cond_init(&queue->not_full, NULL) != 0) {
        pthread_cond_destroy(&queue->not_empty);
        pthread_mutex_destroy(&queue->mutex);
        return false;
    }

    return true;
}

SampleQueueResult sample_queue_push(
    SampleQueue *queue,
    const SensorSample *sample)
{
    if (queue == NULL || sample == NULL) {
        return SAMPLE_QUEUE_ERROR;
    }

    if (pthread_mutex_lock(&queue->mutex) != 0) {
        return SAMPLE_QUEUE_ERROR;
    }

    while (queue->count == SAMPLE_QUEUE_CAPACITY &&
           !queue->closed) {
        if (pthread_cond_wait(&queue->not_full,
                              &queue->mutex) != 0) {
            return unlock_result(queue, SAMPLE_QUEUE_ERROR);
        }
    }

    if (queue->closed) {
        return unlock_result(queue, SAMPLE_QUEUE_CLOSED);
    }

    queue->samples[queue->tail] = *sample;
    queue->tail =
        (queue->tail + 1) % SAMPLE_QUEUE_CAPACITY;
    queue->count++;

    if (pthread_cond_signal(&queue->not_empty) != 0) {
        return unlock_result(queue, SAMPLE_QUEUE_ERROR);
    }

    return unlock_result(queue, SAMPLE_QUEUE_OK);
}

SampleQueueResult sample_queue_pop(
    SampleQueue *queue,
    SensorSample *sample)
{
    if (queue == NULL || sample == NULL) {
        return SAMPLE_QUEUE_ERROR;
    }

    if (pthread_mutex_lock(&queue->mutex) != 0) {
        return SAMPLE_QUEUE_ERROR;
    }

    while (queue->count == 0 && !queue->closed) {
        if (pthread_cond_wait(&queue->not_empty,
                              &queue->mutex) != 0) {
            return unlock_result(queue, SAMPLE_QUEUE_ERROR);
        }
    }

    if (queue->count == 0) {
        return unlock_result(queue, SAMPLE_QUEUE_CLOSED);
    }

    *sample = queue->samples[queue->head];
    queue->head =
        (queue->head + 1) % SAMPLE_QUEUE_CAPACITY;
    queue->count--;

    if (pthread_cond_signal(&queue->not_full) != 0) {
        return unlock_result(queue, SAMPLE_QUEUE_ERROR);
    }

    return unlock_result(queue, SAMPLE_QUEUE_OK);
}

bool sample_queue_close(SampleQueue *queue)
{
    if (queue == NULL) {
        return false;
    }

    if (pthread_mutex_lock(&queue->mutex) != 0) {
        return false;
    }

    queue->closed = true;

    int empty_result =
        pthread_cond_broadcast(&queue->not_empty);
    int full_result =
        pthread_cond_broadcast(&queue->not_full);
    int unlock_status =
        pthread_mutex_unlock(&queue->mutex);

    return empty_result == 0 &&
           full_result == 0 &&
           unlock_status == 0;
}

bool sample_queue_destroy(SampleQueue *queue)
{
    if (queue == NULL) {
        return false;
    }

    /* All threads using the queue must already be stopped. */
    int empty_result =
        pthread_cond_destroy(&queue->not_empty);
    int full_result =
        pthread_cond_destroy(&queue->not_full);
    int mutex_result =
        pthread_mutex_destroy(&queue->mutex);

    return empty_result == 0 &&
           full_result == 0 &&
           mutex_result == 0;
}

SampleQueueResult sample_queue_try_pop(SampleQueue *q, SensorSample *s) {
    if (!q || !s || pthread_mutex_lock(&q->mutex)) return SAMPLE_QUEUE_ERROR;
    if (!q->count) return unlock_result(q,q->closed?SAMPLE_QUEUE_CLOSED:SAMPLE_QUEUE_EMPTY);
    *s=q->samples[q->head];q->head=(q->head+1)%SAMPLE_QUEUE_CAPACITY;q->count--;
    if(pthread_cond_signal(&q->not_full)) return unlock_result(q,SAMPLE_QUEUE_ERROR);
    return unlock_result(q,SAMPLE_QUEUE_OK);
}
