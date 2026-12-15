#include "imu_sensor.h"
#include "../processing/feature_extraction.h"

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <math.h>
#include <devctl.h>
#include <hw/i2c.h>

#define IMU_ADDRESS       0x68
#define EXPECTED_ID       0x70
#define BURST_BYTES       96
#define FIFO_REJECT_BYTES 504
#define WINDOW_TIMEOUT_S  5.0

static int read_registers(int fd, uint8_t reg,
                          uint8_t *output, unsigned count)
{
    struct {
        i2c_sendrecv_t header;
        uint8_t data[BURST_BYTES];
    } message;

    if (output == NULL || count == 0 ||
        count > sizeof(message.data)) {
        return EINVAL;
    }

    memset(&message, 0, sizeof(message));

    message.header.slave.addr = IMU_ADDRESS;
    message.header.slave.fmt = I2C_ADDRFMT_7BIT;
    message.header.send_len = 1;
    message.header.recv_len = count;
    message.header.stop = 1;
    message.data[0] = reg;

    int error = devctl(
        fd, DCMD_I2C_SENDRECV, &message,
        sizeof(i2c_sendrecv_t) + count, NULL
    );

    if (error != 0) {
        fprintf(stderr, "IMU READ address=0x%02X reg=0x%02X bytes=%u: %s (%d)\n",
                IMU_ADDRESS, (unsigned)reg, count, strerror(error), error);
    }
    if (error == 0) {
        memcpy(output, message.data, count);
    }

    return error;
}

static int write_register(int fd, uint8_t reg, uint8_t value)
{
    struct {
        i2c_send_t header;
        uint8_t data[2];
    } message;

    memset(&message, 0, sizeof(message));

    message.header.slave.addr = IMU_ADDRESS;
    message.header.slave.fmt = I2C_ADDRFMT_7BIT;
    message.header.len = 2;
    message.header.stop = 1;
    message.data[0] = reg;
    message.data[1] = value;

    int error = devctl(
        fd, DCMD_I2C_SEND, &message,
        sizeof(i2c_send_t) + 2, NULL
    );
    if (error != 0) {
        fprintf(stderr, "IMU WRITE address=0x%02X reg=0x%02X value=0x%02X: %s (%d)\n",
                IMU_ADDRESS, (unsigned)reg, (unsigned)value, strerror(error), error);
    }
    return error;
}

static int pause_ns(long nanoseconds)
{
    struct timespec remaining = {
        .tv_sec = 0,
        .tv_nsec = nanoseconds
    };

    while (nanosleep(&remaining, &remaining) == -1) {
        if (errno != EINTR) {
            return errno;
        }
    }

    return 0;
}

static double elapsed_seconds(struct timespec now,
                              struct timespec start)
{
    return (double)(now.tv_sec - start.tv_sec) +
           (double)(now.tv_nsec - start.tv_nsec) / 1e9;
}

static int stop_fifo(int fd)
{
    /* Attempt both operations even if the first fails. */
    int first = write_register(fd, 0x23, 0x00);
    int second = write_register(fd, 0x6A, 0x00);

    return first != 0 ? first : second;
}

int imu_sensor_open(const char *device, int *fd_out)
{
    if (fd_out == NULL) {
        return EINVAL;
    }

    *fd_out = -1;

    if (device == NULL) {
        return EINVAL;
    }

    int fd = open(device, O_RDWR);
    if (fd == -1) {
        int error = errno;
        fprintf(stderr, "IMU DEVICE OPEN %s: %s (%d)\n",
                device, strerror(error), error);
        return error;
    }

    uint8_t identity;
    int error = read_registers(fd, 0x75, &identity, 1);

    if (error != 0 || identity != EXPECTED_ID) {
        if (error == 0) {
            fprintf(stderr, "IMU ID expected=0x%02X actual=0x%02X; initialization refused\n",
                    EXPECTED_ID, (unsigned)identity);
        }
        close(fd);
        return error != 0 ? error : ENODEV;
    }
    fprintf(stderr, "IMU: identity 0x%02X at address 0x%02X (bench profile, model unverified)\n",
            (unsigned)identity, IMU_ADDRESS);

    /*
     * Bench settings for the observed 0x70 identity.
     * This does not prove the chip's exact model/authenticity.
     */
    const struct {
        uint8_t reg;
        uint8_t value;
    } settings[] = {
        {0x23, 0x00},  /* Stop FIFO writes */
        {0x6A, 0x00},  /* Disable FIFO/DMP/auxiliary master */
        {0x6B, 0x01},  /* Awake */
        {0x6C, 0x00},  /* Enable axes */
        {0x1B, 0x00},  /* Filtered clock path */
        {0x1A, 0x43},  /* Stop when FIFO full; DLPF=3 */
        {0x1C, 0x00},  /* Accelerometer +/-2 g */
        {0x1D, 0x04},  /* Accelerometer low-pass: 20 Hz */
        {0x19, 0x09},  /* Nominal output rate: 100 Hz */
        {0x37, 0x00},  /* Clear status through INT_STATUS */
        {0x38, 0x10}   /* FIFO-overflow indication */
    };

    for (unsigned i = 0;
         i < sizeof(settings) / sizeof(settings[0]); ++i) {
        error = write_register(fd, settings[i].reg,
                               settings[i].value);
        if (error != 0) {
            goto failed;
        }

        /* Give the oscillator/axes time to settle after waking the device.
         * This is not a substitute for clean power or reliable I2C wiring. */
        if (settings[i].reg == 0x6B) {
            error = pause_ns(100000000L);
            if (error != 0) goto failed;
        }

        uint8_t actual;
        error = read_registers(fd, settings[i].reg, &actual, 1);
        if (error != 0) {
            goto failed;
        }

        if (actual != settings[i].value) {
            fprintf(stderr, "IMU VERIFY reg=0x%02X expected=0x%02X actual=0x%02X\n",
                    (unsigned)settings[i].reg, (unsigned)settings[i].value,
                    (unsigned)actual);
            error = EIO;
            goto failed;
        }
    }

    error = pause_ns(100000000L);
    if (error != 0) {
        goto failed;
    }

    *fd_out = fd;
    return 0;

failed:
    (void)stop_fifo(fd);
    close(fd);
    return error;
}

int imu_sensor_read_window(int fd, ImuWindow *window)
{
    if (window == NULL) {
        return EINVAL;
    }

    /* Never leave an old, apparently valid result after failure. */
    *window = (ImuWindow) {
        .rms_x_g = NAN,
        .rms_y_g = NAN,
        .rms_z_g = NAN,
        .combined_rms_g = NAN,
        .collection_s = NAN
    };

    if (fd < 0) {
        return EBADF;
    }

    unsigned collected = 0;
    unsigned peak_fifo_bytes = 0;
    double max_poll_gap_s = 0.0;
    int error = stop_fifo(fd);
    if (error != 0) {
        return error;
    }

    /* Reset FIFO while disabled. */
    error = write_register(fd, 0x6A, 0x04);
    if (error != 0) {
        goto failed;
    }

    error = pause_ns(1000000L);
    if (error != 0) {
        goto failed;
    }

    uint8_t status;
    error = read_registers(fd, 0x6A, &status, 1);
    if (error != 0) {
        goto failed;
    }

    if (status & 0x04) {
        error = EBUSY;
        goto failed;
    }

    /* Clear old interrupt status. */
    error = read_registers(fd, 0x3A, &status, 1);
    if (error != 0) {
        goto failed;
    }

    error = write_register(fd, 0x6A, 0x40);
    if (error != 0) {
        goto failed;
    }

    double acceleration[3][IMU_WINDOW_SAMPLES];
    struct timespec start, now;

    if (clock_gettime(CLOCK_MONOTONIC, &start) == -1) {
        error = errno;
        goto failed;
    }

    /* Acceleration only: six bytes per X/Y/Z frame. */
    error = write_register(fd, 0x23, 0x08);
    if (error != 0) {
        goto failed;
    }

    struct timespec previous_poll = start;
    while (collected < IMU_WINDOW_SAMPLES) {
        if (clock_gettime(CLOCK_MONOTONIC, &now) == -1) {
            error = errno;
            goto failed;
        }

        double poll_gap = elapsed_seconds(now, previous_poll);
        if (poll_gap > max_poll_gap_s) max_poll_gap_s = poll_gap;
        previous_poll = now;
        if (elapsed_seconds(now, start) > WINDOW_TIMEOUT_S) {
            fprintf(stderr, "IMU TIMEOUT collected=%u/%u elapsed_s=%.6f\n",
                    collected, (unsigned)IMU_WINDOW_SAMPLES,
                    elapsed_seconds(now, start));
            error = ETIMEDOUT;
            goto failed;
        }

        error = read_registers(fd, 0x3A, &status, 1);
        if (error != 0) {
            goto failed;
        }

        if (status & 0x10) {
            fprintf(stderr, "IMU FIFO_OVERFLOW stage=poll INT_STATUS=0x%02X "
                    "collected=%u/%u peak_fifo_bytes=%u max_poll_gap_ms=%.3f\n",
                    (unsigned)status, collected, (unsigned)IMU_WINDOW_SAMPLES,
                    peak_fifo_bytes, max_poll_gap_s * 1000.0);
            error = EOVERFLOW;
            goto failed;
        }

        uint8_t count_bytes[2];
        error = read_registers(fd, 0x72, count_bytes, 2);
        if (error != 0) {
            goto failed;
        }

        unsigned available =
            ((unsigned)count_bytes[0] << 8) | count_bytes[1];

        if (available > peak_fifo_bytes) peak_fifo_bytes = available;
        /* Conservatively reject a nearly full FIFO. No guard relaxation. */
        if (available >= FIFO_REJECT_BYTES) {
            fprintf(stderr, "IMU FIFO_NEAR_FULL count_bytes=%02X:%02X "
                    "available=%u guard=%u collected=%u/%u max_poll_gap_ms=%.3f\n",
                    (unsigned)count_bytes[0], (unsigned)count_bytes[1],
                    available, (unsigned)FIFO_REJECT_BYTES, collected,
                    (unsigned)IMU_WINDOW_SAMPLES, max_poll_gap_s * 1000.0);
            error = EOVERFLOW;
            goto failed;
        }

        unsigned frames = available / 6;

        if (frames == 0) {
            error = pause_ns(1000000L);
            if (error != 0) {
                goto failed;
            }
            continue;
        }

        if (frames > BURST_BYTES / 6) {
            frames = BURST_BYTES / 6;
        }

        if (frames > IMU_WINDOW_SAMPLES - collected) {
            frames = IMU_WINDOW_SAMPLES - collected;
        }

        uint8_t bytes[BURST_BYTES];
        error = read_registers(fd, 0x74, bytes, frames * 6);
        if (error != 0) {
            goto failed;
        }

        for (unsigned frame = 0; frame < frames; ++frame) {
            for (unsigned axis = 0; axis < 3; ++axis) {
                unsigned offset = frame * 6 + axis * 2;

                int raw = ((unsigned)bytes[offset] << 8) |
                          bytes[offset + 1];

                if (raw >= 32768) {
                    raw -= 65536;
                }

                if (raw == -32768 || raw == 32767) {
                    error = ERANGE;
                    goto failed;
                }

                acceleration[axis][collected] =
                    raw / 16384.0;
            }

            ++collected;
        }
    }

    /* Stop new writes before the final overflow check. */
    error = write_register(fd, 0x23, 0x00);
    if (error != 0) {
        goto failed;
    }

    error = read_registers(fd, 0x3A, &status, 1);
    if (error != 0) {
        goto failed;
    }

    if (status & 0x10) {
        fprintf(stderr, "IMU FIFO_OVERFLOW stage=final INT_STATUS=0x%02X "
                "collected=%u/%u peak_fifo_bytes=%u max_poll_gap_ms=%.3f\n",
                (unsigned)status, collected, (unsigned)IMU_WINDOW_SAMPLES,
                peak_fifo_bytes, max_poll_gap_s * 1000.0);
        error = EOVERFLOW;
        goto failed;
    }

    error = stop_fifo(fd);
    if (error != 0) {
        goto failed;
    }

    if (clock_gettime(CLOCK_MONOTONIC, &now) == -1) {
        error = errno;
        goto failed;
    }

    double rms[3];

    for (unsigned axis = 0; axis < 3; ++axis) {
        if (!feature_vibration_rms_g(
                acceleration[axis],
                IMU_WINDOW_SAMPLES,
                &rms[axis])) {
            error = ERANGE;
            goto failed;
        }
    }

    ImuWindow result = {
        .rms_x_g = rms[0],
        .rms_y_g = rms[1],
        .rms_z_g = rms[2],
        .combined_rms_g = sqrt(
            rms[0] * rms[0] +
            rms[1] * rms[1] +
            rms[2] * rms[2]),
        .collection_s = elapsed_seconds(now, start)
    };

    fprintf(stderr, "IMU FIFO_OK frames=%u peak_fifo_bytes=%u "
            "max_poll_gap_ms=%.3f collection_s=%.6f\n",
            collected, peak_fifo_bytes, max_poll_gap_s * 1000.0,
            result.collection_s);
    *window = result;
    return 0;

failed:
    fprintf(stderr, "IMU WINDOW_FAILED error=%d collected=%u/%u "
            "peak_fifo_bytes=%u max_poll_gap_ms=%.3f\n",
            error, collected, (unsigned)IMU_WINDOW_SAMPLES,
            peak_fifo_bytes, max_poll_gap_s * 1000.0);
    (void)stop_fifo(fd);
    return error;
}

int imu_sensor_close(int fd)
{
    if (fd < 0) {
        return EBADF;
    }

    int error = stop_fifo(fd);

    if (close(fd) == -1 && error == 0) {
        error = errno;
    }

    return error;
}
