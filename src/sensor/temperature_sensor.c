#include "temperature_sensor.h"
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>

/* Pi 4 / BCM2711 only. One externally powered sensor on GPIO17. */
#define GPIO_BASE ((off_t)0xFE200000ULL)
#define MAP_SIZE 4096
#define GPFSEL1 (0x04 / 4)
#define GPCLR0 (0x28 / 4)
#define GPLEV0 (0x34 / 4)
#define GPPUPPDN1 (0xE8 / 4)
#define PIN_MASK (1u << 17)
#define FUNC_SHIFT 21
#define FUNC_MASK (7u << FUNC_SHIFT)

struct TemperatureSensor {
    volatile uint32_t *gpio;
    uint8_t rom[8];
    int clock_error;
    const char *phase;
    const char *fault;
    uint64_t observed_ns;
};

static void select_function(TemperatureSensor *sensor, unsigned function)
{
    uint32_t value = sensor->gpio[GPFSEL1];

    sensor->gpio[GPFSEL1] =
        (value & ~FUNC_MASK) | (function << FUNC_SHIFT);

    __sync_synchronize();
    (void)sensor->gpio[GPFSEL1];
}

static void release_line(TemperatureSensor *sensor)
{
    /* Input mode releases the line to the external pull-up. */
    select_function(sensor, 0);
}

static void drive_low(TemperatureSensor *sensor)
{
    /* Set the output latch LOW before enabling output. */
    sensor->gpio[GPCLR0] = PIN_MASK;
    __sync_synchronize();
    select_function(sensor, 1);
}

static int line_high(TemperatureSensor *sensor)
{
    return (sensor->gpio[GPLEV0] & PIN_MASK) != 0;
}

static uint64_t now_ns(TemperatureSensor *sensor)
{
    struct timespec time;

    if (clock_gettime(CLOCK_MONOTONIC, &time) == -1) {
        sensor->clock_error = errno ? errno : EIO;
        release_line(sensor);
        return 0;
    }

    return (uint64_t)time.tv_sec * 1000000000ULL +
           (uint64_t)time.tv_nsec;
}

static void wait_until(TemperatureSensor *sensor, uint64_t deadline)
{
    while (!sensor->clock_error && now_ns(sensor) < deadline) {
        /* Busy wait only for these short diagnostic pulses. */
    }
}

static int reset_bus(TemperatureSensor *sensor)
{
    if (sensor->clock_error || !line_high(sensor)) {
        sensor->fault = sensor->clock_error ? "clock_failure" : "line_not_idle_high";
        return -1;
    }

    uint64_t start = now_ns(sensor);
    if (sensor->clock_error) return -1;
    drive_low(sensor);
    uint64_t held = now_ns(sensor);

    wait_until(sensor, held + 500000ULL);
    release_line(sensor);

    uint64_t released = now_ns(sensor);

    wait_until(sensor, released + 65000ULL);

    int present = !line_high(sensor);
    uint64_t sampled = now_ns(sensor);

    wait_until(sensor, released + 500000ULL);
    int recovered = line_high(sensor);

    if (released - start > 900000ULL ||
        sampled - released > 74000ULL) {
        sensor->fault = "reset_timing_rejected";
        sensor->observed_ns = sampled - released;
        return -1;
    }
    if (sensor->clock_error || !present || !recovered) {
        sensor->fault = sensor->clock_error ? "clock_failure" :
            !present ? "presence_not_observed" : "line_did_not_recover";
        return -1;
    }
    return 0;
}

static int write_bit(TemperatureSensor *sensor, unsigned bit)
{
    if (sensor->clock_error || !line_high(sensor)) {
        sensor->fault = sensor->clock_error ? "clock_failure" : "line_not_idle_high";
        return -1;
    }

    /* Bound the entire LOW interval, including GPIO access overhead. */
    uint64_t start = now_ns(sensor);
    if (sensor->clock_error) return -1;
    drive_low(sensor);
    uint64_t held = now_ns(sensor);

    wait_until(sensor, held + (bit ? 6000ULL : 65000ULL));
    release_line(sensor);

    uint64_t released = now_ns(sensor);
    uint64_t low_duration = released - start;

    /* Reject a pulse that exceeded its permitted low time. */
    if ((bit && low_duration > 14000ULL) ||
        (!bit && low_duration > 120000ULL)) {
        sensor->fault = bit ? "write_1_timing_rejected" : "write_0_timing_rejected";
        sensor->observed_ns = low_duration;
        return -1;
    }

    /* Keep at least 1 us of recovery even after a delayed release. */
    uint64_t end = start + 100000ULL;
    if (end < released + 1000ULL) end = released + 1000ULL;
    wait_until(sensor, end);
    return sensor->clock_error ? -1 : 0;
}

static int read_bit(TemperatureSensor *sensor, unsigned *bit)
{
    if (sensor->clock_error || !line_high(sensor)) {
        sensor->fault = sensor->clock_error ? "clock_failure" : "line_not_idle_high";
        return -1;
    }

    uint64_t start = now_ns(sensor);
    if (sensor->clock_error) return -1;

    drive_low(sensor);
    wait_until(sensor, start + 3000ULL);
    release_line(sensor);

    wait_until(sensor, start + 12000ULL);

    unsigned value = (unsigned)line_high(sensor);
    uint64_t sampled = now_ns(sensor);

    /* Data must be sampled within 15 us of slot start. */
    if (sampled - start >= 15000ULL) {
        sensor->fault = "read_slot_timing_rejected";
        sensor->observed_ns = sampled - start;
        return -1;
    }

    wait_until(sensor, start + 100000ULL);
    *bit = value;
    return sensor->clock_error ? -1 : 0;
}

static int write_byte(TemperatureSensor *sensor, uint8_t value)
{
    for (unsigned bit = 0; bit < 8; ++bit) {
        if (write_bit(sensor, (value >> bit) & 1u) != 0) {
            return -1;
        }
    }

    return 0;
}

static int read_bytes(TemperatureSensor *sensor, uint8_t *bytes, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) {
        bytes[i] = 0;

        for (unsigned bit = 0; bit < 8; ++bit) {
            unsigned value;

            if (read_bit(sensor, &value) != 0) {
                return -1;
            }

            bytes[i] |= (uint8_t)(value << bit);
        }
    }

    return 0;
}

static uint8_t crc8(const uint8_t *bytes, unsigned count)
{
    uint8_t crc = 0;

    for (unsigned i = 0; i < count; ++i) {
        uint8_t value = bytes[i];

        for (unsigned bit = 0; bit < 8; ++bit) {
            unsigned mix = (crc ^ value) & 1u;
            crc >>= 1;

            if (mix) {
                crc ^= 0x8C;
            }

            value >>= 1;
        }
    }

    return crc;
}

static int select_sensor(TemperatureSensor *sensor, const uint8_t rom[8])
{
    if (reset_bus(sensor) != 0 || write_byte(sensor, 0x55) != 0) {
        return -1;
    }

    for (unsigned i = 0; i < 8; ++i) {
        if (write_byte(sensor, rom[i]) != 0) {
            return -1;
        }
    }

    return 0;
}

/* CRC and decoding are deliberately independent of GPIO access. */
static int decode_temperature(const uint8_t scratchpad[9], double *c)
{
    *c = NAN;
    if (crc8(scratchpad, 8) != scratchpad[8]) return EBADMSG;
    if ((scratchpad[4] & 0x9F) != 0x1F) return EPROTO;
    unsigned resolution = 9u + ((scratchpad[4] >> 5) & 3u);
    unsigned raw = ((unsigned)scratchpad[1] << 8) | scratchpad[0];
    raw &= ~((1u << (12u - resolution)) - 1u);
    int signed_raw = (int)raw;
    if (raw & 0x8000u) signed_raw -= 65536;
    double value = signed_raw / 16.0;
    if (value < -55.0 || value > 125.0) return ERANGE;
    *c = value;
    return 0;
}

static int identify(TemperatureSensor *sensor)
{
    sensor->phase = "identify_read_rom";
    if (reset_bus(sensor) != 0 || write_byte(sensor, 0x33) != 0 ||
        read_bytes(sensor, sensor->rom, 8) != 0) return EAGAIN;
    if (crc8(sensor->rom, 7) != sensor->rom[7]) return EBADMSG;
    if (sensor->rom[0] != 0x28) return ENODEV;
    unsigned external_power;
    sensor->phase = "identify_external_power";
    if (select_sensor(sensor, sensor->rom) != 0 ||
        write_byte(sensor, 0xB4) != 0 ||
        read_bit(sensor, &external_power) != 0) return EAGAIN;
    return external_power ? 0 : ENOTSUP;
}

int temperature_sensor_open(TemperatureSensor **out)
{
    if (out == NULL) return EINVAL;
    *out = NULL;
    TemperatureSensor *sensor = calloc(1, sizeof(*sensor));
    if (sensor == NULL) return ENOMEM;
    void *mapping = mmap(NULL, MAP_SIZE,
        PROT_READ | PROT_WRITE | PROT_NOCACHE,
        MAP_SHARED | MAP_PHYS, -1, GPIO_BASE);
    if (mapping == MAP_FAILED) {
        int error = errno ? errno : EIO;
        free(sensor);
        return error;
    }
    sensor->gpio = mapping;
    /* Do not take over a pin assigned to some other peripheral. */
    unsigned function = (sensor->gpio[GPFSEL1] >> FUNC_SHIFT) & 7u;
    unsigned pull = (sensor->gpio[GPPUPPDN1] >> 2) & 3u;
    if (function != 0 || pull != 0) {
        (void)munmap(mapping, MAP_SIZE);
        free(sensor);
        return EBUSY;
    }
    int error = EBUSY;
    if (line_high(sensor)) {
        for (unsigned attempt = 0; attempt < 3; ++attempt) {
            sensor->fault = NULL;
            sensor->observed_ns = 0;
            error = identify(sensor);
            release_line(sensor);
            if (error != 0) {
                fprintf(stderr, "TEMP identify attempt=%u/3 phase=%s fault=%s error=%d observed_ns=%llu\n",
                    attempt + 1, sensor->phase ? sensor->phase : "unknown",
                    sensor->fault ? sensor->fault : "protocol_or_crc", error,
                    (unsigned long long)sensor->observed_ns);
            }
            if (sensor->clock_error) { error = sensor->clock_error; break; }
            if (error != EAGAIN && error != EBADMSG) break;
        }
    }
    if (error != 0) {
        (void)temperature_sensor_close(sensor);
        return error;
    }
    fprintf(stderr, "TEMP driver R5.1: conversion-start BUSY check enabled; CRC and timing guards retained\n");
    *out = sensor;
    return 0;
}

/* A high completion bit after an 800 ms wait is NOT proof that Convert T
 * was accepted: an idle device also returns high. Require an observed busy
 * response immediately after Convert T, conservatively rejecting uncertainty.
 * This does not detect every possible power reset later in the conversion.
 * read_operation is a real 1-Wire read in production; injectable for unit tests.
 */
static int confirm_conversion_started(TemperatureSensor *sensor,
        int (*read_operation)(TemperatureSensor *, unsigned *))
{
    if (sensor == NULL || read_operation == NULL) return EINVAL;
    unsigned response = 1;
    if (read_operation(sensor, &response) != 0) return EAGAIN;
    if (response != 0) {
        sensor->fault = "conversion_start_not_observed_busy";
        return EAGAIN;
    }
    return 0;
}

static int read_once(TemperatureSensor *sensor, double *c)
{
    sensor->phase = "select_before_convert";
    if (select_sensor(sensor, sensor->rom) != 0) return EAGAIN;
    sensor->phase = "send_convert_T";
    if (write_byte(sensor, 0x44) != 0) return EAGAIN;
    sensor->phase = "confirm_conversion_busy";
    int error = confirm_conversion_started(sensor, read_bit);
    if (error != 0) return error;
    release_line(sensor);
    sensor->phase = "wait_for_conversion";
    /* External VDD only. Interrupted waits are not accepted as conversions. */
    if (usleep(800000) != 0) return errno ? errno : EINTR;
    unsigned complete;
    sensor->phase = "confirm_conversion_complete";
    if (read_bit(sensor, &complete) != 0) return EAGAIN;
    if (!complete) {
        sensor->fault = "conversion_still_busy";
        return ETIMEDOUT;
    }
    uint8_t scratchpad[9];
    sensor->phase = "select_before_scratchpad";
    if (select_sensor(sensor, sensor->rom) != 0) return EAGAIN;
    sensor->phase = "send_read_scratchpad";
    if (write_byte(sensor, 0xBE) != 0) return EAGAIN;
    sensor->phase = "read_scratchpad";
    if (read_bytes(sensor, scratchpad, 9) != 0) return EAGAIN;
    sensor->phase = "validate_scratchpad";
    error = decode_temperature(scratchpad, c);
    if (error == 0 && *c == 85.0) {
        fprintf(stderr, "TEMP CAUTION: 85.0000 C returned after observed BUSY/completion and CRC; "
            "also a power-on value. Reading RETAINED for fail-safe classification; "
            "power stability/freshness needs independent verification.\n");
    }
    return error;
}

int temperature_sensor_read_c(TemperatureSensor *sensor, double *c)
{
    if (c == NULL) return EINVAL;
    *c = NAN;
    if (sensor == NULL) return EINVAL;
    if (sensor->clock_error) return sensor->clock_error;
    int error = EIO;
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
        double fresh = NAN;
        sensor->fault = NULL;
        sensor->observed_ns = 0;
        error = read_once(sensor, &fresh);
        release_line(sensor);
        if (sensor->clock_error) return sensor->clock_error;
        if (error == 0) { *c = fresh; return 0; }
        fprintf(stderr, "TEMP read attempt=%u/3 phase=%s fault=%s error=%d observed_ns=%llu\n",
            attempt + 1, sensor->phase ? sensor->phase : "unknown",
            sensor->fault ? sensor->fault : "protocol_or_crc", error,
            (unsigned long long)sensor->observed_ns);
        if (error != EAGAIN && error != EBADMSG && error != ETIMEDOUT)
            break;
    }
    return error;
}

int temperature_sensor_close(TemperatureSensor *sensor)
{
    if (sensor == NULL) return 0;
    release_line(sensor);
    int result = munmap((void *)sensor->gpio, MAP_SIZE);
    int error = result == 0 ? 0 : (errno ? errno : EIO);
    free(sensor);
    return error;
}
