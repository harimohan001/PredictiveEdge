#include "sensor_task.h"
#include "sensor_sim.h"
#include "imu_sensor.h"
#include "temperature_sensor.h"

#include "../common/periodic.h"
#include "../common/timestamp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static int run_simulation(SensorTaskContext *context,
                          double start_time)
{
    PeriodicSchedule schedule = {0};

    if (!periodic_start(&schedule, context->simulation_period_ms)) {
        fprintf(stderr, "Sensor: schedule initialization failed\n");
        return EXIT_FAILURE;
    }

    const size_t sample_count = sensor_sim_count(context->scenario);

    for (size_t i = 0; i < sample_count; ++i) {
        if (atomic_load(context->abort_flag)) return EXIT_FAILURE;
        SensorSample sample;
        double now;

        if (!sensor_sim_read(context->scenario,i, &sample)) {
            fprintf(stderr, "Sensor: reading %zu failed\n", i + 1);
            return EXIT_FAILURE;
        }

        if (!timestamp_monotonic_seconds(&now)) {
            fprintf(stderr, "Sensor: timestamp failed\n");
            return EXIT_FAILURE;
        }

        sample.elapsed_s = now - start_time;
        sample.monotonic_s = now;

        SampleQueueResult pushed =
            sample_queue_push(context->queue, &sample);

        if (pushed != SAMPLE_QUEUE_OK) {
            fprintf(stderr,
                    "Sensor: queue write stopped or failed\n");
            return EXIT_FAILURE;
        }

        if (i + 1 < sample_count &&
            !periodic_wait_next(&schedule)) {
            fprintf(stderr, "Sensor: periodic wait failed\n");
            return EXIT_FAILURE;
        }
    }

    return EXIT_SUCCESS;
}

static int run_hardware(SensorTaskContext *context,
                        double start_time)
{
    if (context->hardware_windows == 0) {
        fprintf(stderr,
                "Sensor: hardware window count must be positive\n");
        return EXIT_FAILURE;
    }

    int fd;
    int error = imu_sensor_open(context->i2c_device, &fd);

    if (error != 0) {
        fprintf(stderr, "Sensor: IMU open failed: %s (%d)\n",
                strerror(error), error);
        fprintf(stderr, "See preceding IMU diagnostic. Stop motor power before "
                "inspection; do not bypass identity/readback checks.\n");
        return EXIT_FAILURE;
    }

    int result = EXIT_FAILURE;
    TemperatureSensor *temperature = NULL;
    if (context->temperature_enabled) {
        error = temperature_sensor_open(&temperature);
        if (error != 0) {
            fprintf(stderr, "Sensor: temperature open failed: %s (%d)\n"
                    "Check single probe, external 3.3 V, 4.7k pull-up, "
                    "GPIO17 INPUT/pull NONE, root/MMIO policy.\n",
                    strerror(error), error);
            goto cleanup;
        }
    }

    for (size_t i = 0; i < context->hardware_windows; ++i) {
        if (atomic_load(context->abort_flag)) goto cleanup;
        ImuWindow window;

        error = imu_sensor_read_window(fd, &window);

        if (error != 0) {
            fprintf(stderr,
                    "Sensor: hardware window %zu failed: %s (%d)\n",
                    i + 1, strerror(error), error);
            goto cleanup;
        }

        /* FIFO collection has stopped before software 1-Wire timing. */
        double temperature_c = NAN;
        if (context->temperature_enabled) {
            error = temperature_sensor_read_c(temperature, &temperature_c);
            if (error != 0) {
                fprintf(stderr, "Sensor: temperature window %zu failed: %s (%d)\n",
                        i + 1, strerror(error), error);
                goto cleanup;
            }
        }

        double now;

        if (!timestamp_monotonic_seconds(&now)) {
            fprintf(stderr, "Sensor: timestamp failed\n");
            goto cleanup;
        }

        SensorSample sample = {
            /* Sequential measurement, not motor winding temperature. */
            .temperature_c = temperature_c,

            /* Explicitly combined three-axis, mean-removed RMS. */
            .vibration_rms_g = window.combined_rms_g,

            /* Time after both acquisitions; they are not simultaneous. */
            .elapsed_s = now - start_time,
            .monotonic_s = now
        };

        SampleQueueResult pushed =
            sample_queue_push(context->queue, &sample);

        if (pushed != SAMPLE_QUEUE_OK) {
            fprintf(stderr,
                    "Sensor: hardware queue write stopped or failed\n");
            goto cleanup;
        }
    }

    result = EXIT_SUCCESS;

cleanup:
    error = temperature_sensor_close(temperature);
    if (error != 0) {
        fprintf(stderr, "Sensor: temperature cleanup failed: %s (%d)\n",
                strerror(error), error);
        result = EXIT_FAILURE;
    }
    error = imu_sensor_close(fd);

    if (error != 0) {
        fprintf(stderr, "Sensor: IMU cleanup failed: %s (%d)\n",
                strerror(error), error);
        result = EXIT_FAILURE;
    }

    return result;
}

void *sensor_task_run(void *argument)
{
    SensorTaskContext *context = argument;

    if (context == NULL || context->queue == NULL ||
        context->abort_flag == NULL || context->shared_result == NULL) {
        return NULL;
    }

    context->result = EXIT_FAILURE;

    double start_time;

    if (!timestamp_monotonic_seconds(&start_time)) {
        fprintf(stderr, "Sensor: starting clock failed\n");
        goto finish;
    }

    switch (context->mode) {
    case SENSOR_MODE_SIMULATION:
        context->result = run_simulation(context, start_time);
        break;

    case SENSOR_MODE_HARDWARE:
        context->result = run_hardware(context, start_time);
        break;

    default:
        fprintf(stderr, "Sensor: invalid acquisition mode\n");
        break;
    }

finish:
    /* Publish producer result before signaling end-of-stream. */
    atomic_store(context->shared_result, context->result);
    if (!sample_queue_close(context->queue)) {
        fprintf(stderr, "Sensor: queue closure failed\n");
        context->result = EXIT_FAILURE;
        atomic_store(context->abort_flag, true);
    }

    /* Never call exit() from a worker: main owns coordinated shutdown,
     * motor-stop handling, joins, CSV finalization, and lock cleanup. */
    atomic_store(context->shared_result, context->result);
    return NULL;
}
