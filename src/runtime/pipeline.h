#ifndef PIPELINE_H
#define PIPELINE_H
#include <stdatomic.h>
#include <signal.h>
#include "config.h"
#include "event_queue.h"
#include "../common/sample_queue.h"
#include "../control/motor_stop.h"
typedef struct {
    Config config;
    SampleQueue samples;
    EventQueue decisions,logs;
    MotorStop motor;
    atomic_bool abort;
    atomic_int failed,sensor_result;
    double start_s;
    volatile sig_atomic_t *signal_number;
} Pipeline;
void *prediction_task(void *);
void *alert_task(void *);
void pipeline_fail(Pipeline *,const char *);
#endif
