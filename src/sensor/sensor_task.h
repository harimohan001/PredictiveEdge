#ifndef SENSOR_TASK_H
#define SENSOR_TASK_H

#include <stddef.h>
#include <stdbool.h>
#include <stdatomic.h>
#include "../common/sample_queue.h"

typedef enum {
    SENSOR_MODE_SIMULATION = 0,
    SENSOR_MODE_HARDWARE
} SensorMode;

typedef struct {
    SampleQueue *queue;

    SensorMode mode;

    /* Used only in hardware mode. Must be greater than zero. */
    size_t hardware_windows;

    /* Hardware: fresh DS18B20 conversion after each IMU window. */
    bool temperature_enabled;

    /* Read by main only after pthread_join(). */
    int result;
    atomic_bool *abort_flag;
    atomic_int *shared_result;
    const char *i2c_device, *scenario;
    unsigned simulation_period_ms;
} SensorTaskContext;

void *sensor_task_run(void *argument);

#endif /* SENSOR_TASK_H */
