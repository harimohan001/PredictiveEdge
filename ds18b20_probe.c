#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>

/* Raspberry Pi 4 BCM2711 only. GPIO17 = physical pin 11. */
#define GPIO_BASE  ((off_t)0xFE200000ULL)
#define MAP_SIZE   4096

#define GPFSEL1    (0x04 / 4)
#define GPCLR0     (0x28 / 4)
#define GPLEV0     (0x34 / 4)
#define GPPUPPDN1  (0xE8 / 4)

#define PIN_MASK   (1u << 17)
#define FUNC_SHIFT 21
#define FUNC_MASK  (7u << FUNC_SHIFT)

static volatile uint32_t *gpio;
static volatile sig_atomic_t stopping;

static void select_function(unsigned function)
{
    uint32_t value = gpio[GPFSEL1];

    gpio[GPFSEL1] =
        (value & ~FUNC_MASK) | (function << FUNC_SHIFT);

    __sync_synchronize();
    (void)gpio[GPFSEL1];
}

static void release_line(void)
{
    /* Input mode releases the line to the external pull-up. */
    select_function(0);
}

static void drive_low(void)
{
    /* Set the output latch LOW before enabling output. */
    gpio[GPCLR0] = PIN_MASK;
    __sync_synchronize();
    select_function(1);
}

static int line_high(void)
{
    return (gpio[GPLEV0] & PIN_MASK) != 0;
}

static uint64_t now_ns(void)
{
    struct timespec time;

    if (clock_gettime(CLOCK_MONOTONIC, &time) == -1) {
        release_line();
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }

    return (uint64_t)time.tv_sec * 1000000000ULL +
           (uint64_t)time.tv_nsec;
}

static void wait_until(uint64_t deadline)
{
    while (now_ns() < deadline) {
        /* Busy wait only for these short diagnostic pulses. */
    }
}

static void request_stop(int signal_number)
{
    (void)signal_number;
    stopping = 1;
}

static int reset_bus(void)
{
    if (stopping || !line_high()) {
        return -1;
    }

    drive_low();
    uint64_t start = now_ns();

    wait_until(start + 500000ULL);
    release_line();

    uint64_t released = now_ns();

    wait_until(released + 65000ULL);

    int present = !line_high();
    uint64_t sampled = now_ns();

    wait_until(released + 500000ULL);
    int recovered = line_high();

    if (released - start > 900000ULL ||
        sampled - released > 74000ULL) {
        return -1;
    }

    return present && recovered ? 0 : -1;
}

static int write_bit(unsigned bit)
{
    if (stopping || !line_high()) {
        return -1;
    }

    drive_low();
    uint64_t start = now_ns();

    wait_until(start + (bit ? 6000ULL : 65000ULL));
    release_line();

    uint64_t low_duration = now_ns() - start;

    /* Reject a pulse that exceeded its permitted low time. */
    if ((bit && low_duration > 14000ULL) ||
        (!bit && low_duration > 120000ULL)) {
        return -1;
    }

    wait_until(start + 100000ULL);
    return 0;
}

static int read_bit(unsigned *bit)
{
    if (stopping || !line_high()) {
        return -1;
    }

    uint64_t start = now_ns();

    drive_low();
    wait_until(start + 3000ULL);
    release_line();

    wait_until(start + 12000ULL);

    unsigned value = (unsigned)line_high();
    uint64_t sampled = now_ns();

    /* Data must be sampled within 15 us of slot start. */
    if (sampled - start >= 15000ULL) {
        return -1;
    }

    wait_until(start + 100000ULL);
    *bit = value;
    return 0;
}

static int write_byte(uint8_t value)
{
    for (unsigned bit = 0; bit < 8; ++bit) {
        if (write_bit((value >> bit) & 1u) != 0) {
            return -1;
        }
    }

    return 0;
}

static int read_bytes(uint8_t *bytes, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) {
        bytes[i] = 0;

        for (unsigned bit = 0; bit < 8; ++bit) {
            unsigned value;

            if (read_bit(&value) != 0) {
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

static int select_sensor(const uint8_t rom[8])
{
    if (reset_bus() != 0 || write_byte(0x55) != 0) {
        return -1;
    }

    for (unsigned i = 0; i < 8; ++i) {
        if (write_byte(rom[i]) != 0) {
            return -1;
        }
    }

    return 0;
}

int main(void)
{
    void *mapping = mmap(
        NULL, MAP_SIZE,
        PROT_READ | PROT_WRITE | PROT_NOCACHE,
        MAP_SHARED | MAP_PHYS,
        -1, GPIO_BASE
    );

    if (mapping == MAP_FAILED) {
        perror("GPIO memory mapping");
        fprintf(stderr,
                "Run on the Pi as root. Physical-memory access "
                "must be permitted by the QNX security policy.\n");
        return EXIT_FAILURE;
    }

    gpio = mapping;

    unsigned function =
        (gpio[GPFSEL1] >> FUNC_SHIFT) & 7u;

    /* GPIO17 uses bits 3:2 in this pull-control register. */
    unsigned pull = (gpio[GPPUPPDN1] >> 2) & 3u;

    if (function != 0 || pull != 0) {
        fprintf(stderr,
                "GPIO17 must first be INPUT with pull=NONE.\n");
        munmap(mapping, MAP_SIZE);
        return EXIT_FAILURE;
    }

    if (!line_high()) {
        fprintf(stderr,
                "Data line is LOW before reset. Stop and "
                "check wiring/pull-up with power disconnected.\n");
        munmap(mapping, MAP_SIZE);
        return EXIT_FAILURE;
    }

    signal(SIGINT, request_stop);
    signal(SIGTERM, request_stop);

    int result = EXIT_FAILURE;
    uint8_t rom[8];

    puts("Reading ROM identity and CRC...");
    fflush(stdout);

    /*
     * Read ROM is appropriate only when one sensor
     * is connected to this 1-Wire bus.
     */
    if (reset_bus() != 0 ||
        write_byte(0x33) != 0 ||
        read_bytes(rom, 8) != 0) {
        fprintf(stderr, "ROM transaction failed: timing or bus error.\n");
        goto cleanup;
    }

    printf("ROM bytes:");
    for (unsigned i = 0; i < 8; ++i) {
        printf(" %02X", (unsigned)rom[i]);
    }
    putchar('\n');

    if (crc8(rom, 7) != rom[7]) {
        fprintf(stderr, "ROM CRC failed; identity not accepted.\n");
        goto cleanup;
    }

    if (rom[0] != 0x28) {
        fprintf(stderr,
                "Unexpected family 0x%02X; expected DS18B20 family 0x28.\n",
                (unsigned)rom[0]);
        goto cleanup;
    }

    puts("Family 0x28 and ROM CRC accepted.");

    /* Confirm external power; this test does not support parasite power. */
    unsigned external_power;

    if (select_sensor(rom) != 0 ||
        write_byte(0xB4) != 0 ||
        read_bit(&external_power) != 0) {
        fprintf(stderr, "Power-mode transaction failed.\n");
        goto cleanup;
    }

    if (!external_power) {
        fprintf(stderr,
                "Sensor reports parasite power. Stop and verify "
                "the VDD connection with power disconnected.\n");
        goto cleanup;
    }

    puts("External power reported. Reading three temperatures...");

    for (unsigned reading = 1; reading <= 3; ++reading) {
        if (select_sensor(rom) != 0 ||
            write_byte(0x44) != 0) {
            fprintf(stderr, "Conversion command failed.\n");
            goto cleanup;
        }

        /*
         * Externally powered conversion:
         * allow more than the specified 750 ms maximum.
         */
        release_line();

        if (usleep(800000) != 0 || stopping) {
            fprintf(stderr, "Conversion wait interrupted.\n");
            goto cleanup;
        }

        unsigned complete;

        if (read_bit(&complete) != 0 || !complete) {
            fprintf(stderr,
                    "Conversion not confirmed complete; "
                    "no temperature accepted.\n");
            goto cleanup;
        }

        uint8_t scratchpad[9];

        if (select_sensor(rom) != 0 ||
            write_byte(0xBE) != 0 ||
            read_bytes(scratchpad, 9) != 0) {
            fprintf(stderr, "Scratchpad transaction failed.\n");
            goto cleanup;
        }

        if (crc8(scratchpad, 8) != scratchpad[8]) {
            fprintf(stderr,
                    "Scratchpad CRC failed; temperature rejected.\n");
            goto cleanup;
        }

        /* Valid DS18B20 configuration bytes: 1F, 3F, 5F, 7F. */
        if ((scratchpad[4] & 0x9F) != 0x1F) {
            fprintf(stderr,
                    "Unexpected configuration byte; "
                    "temperature rejected.\n");
            goto cleanup;
        }

        unsigned resolution =
            9u + ((scratchpad[4] >> 5) & 3u);

        unsigned raw =
            ((unsigned)scratchpad[1] << 8) | scratchpad[0];

        /* Lower-resolution modes have undefined low bits. */
        unsigned unused_bits = 12u - resolution;
        raw &= ~((1u << unused_bits) - 1u);

        int signed_raw = (int)raw;

        if (raw & 0x8000u) {
            signed_raw -= 65536;
        }

        double temperature_c = signed_raw / 16.0;

        if (temperature_c < -55.0 || temperature_c > 125.0) {
            fprintf(stderr,
                    "Temperature outside sensor range; rejected.\n");
            goto cleanup;
        }

        printf(
            "Reading %u: %.4f C | %u-bit | "
            "Conversion complete | CRC OK\n",
            reading, temperature_c, resolution
        );
        fflush(stdout);
    }

    puts("Temperature bench test complete.");
    result = EXIT_SUCCESS;

cleanup:
    release_line();
    munmap(mapping, MAP_SIZE);
    return result;
}
