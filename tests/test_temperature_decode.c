/* TEST ONLY: fake MMIO/clock. Does not validate physical timing. */
#define _DEFAULT_SOURCE
#include <assert.h>
#include <stdint.h>
#include <errno.h>
#include <time.h>
#include <sys/mman.h>
static int fail_clock;
static int test_clock_gettime(clockid_t c, struct timespec *t) {
    if(fail_clock) { errno=EIO; return -1; }
    return clock_gettime(c,t);
}
static void *test_mmap(void *a,size_t b,int c,int d,int e,off_t f) {
    (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;
    errno=EACCES; return MAP_FAILED;
}
#define clock_gettime test_clock_gettime
#define mmap test_mmap
#ifndef PROT_NOCACHE
#define PROT_NOCACHE 0
#endif
#ifndef MAP_PHYS
#define MAP_PHYS 0
#endif
#include "../src/sensor/temperature_sensor.c"
#undef clock_gettime
#undef mmap
#include <stdio.h>
static void check(unsigned raw, unsigned config, double expected, int error) {
    uint8_t s[9]={(uint8_t)raw,(uint8_t)(raw>>8),0x4b,0x46,
                  (uint8_t)config,0xff,0x0c,0x10,0};
    s[8]=crc8(s,8);
    double value;
    assert(decode_temperature(s,&value)==error);
    if(error) assert(isnan(value)); else assert(fabs(value-expected)<1e-12);
    s[0]^=1;
    assert(decode_temperature(s,&value)==EBADMSG && isnan(value));
}
int main(void) {
    uint8_t rom[]={0x28,0xab,0x71,0xc9,0,0,0,0xb0};
    assert(crc8(rom,7)==rom[7]);
    check(427,0x7f,26.6875,0);
    check(0xff5e,0x7f,-10.125,0);
    check(0x0197,0x1f,25,0); /* 9-bit undefined low bits masked */
    check(0x0197,0x3f,25.25,0);
    check(0x0197,0x5f,25.375,0);
    check(0x0197,0x7f,25.4375,0);
    check(0xfc90,0x7f,-55,0);
    check(2000,0x7f,125,0);
    check(2001,0x7f,0,ERANGE);
    check(0,0,0,EPROTO);
    assert(temperature_sensor_open(NULL)==EINVAL);
    TemperatureSensor *s=(void *)1;
    assert(temperature_sensor_open(&s)==EACCES && s==NULL);
    double v=1;
    assert(temperature_sensor_read_c(NULL,&v)==EINVAL && isnan(v));
    assert(temperature_sensor_close(NULL)==0);
    /* Failure during a timing loop must return and release GPIO17. */
    uint32_t regs[1024]={0};
    TemperatureSensor fake={.gpio=regs};
    regs[GPFSEL1]=1u<<FUNC_SHIFT;
    fail_clock=1;
    wait_until(&fake,1000000000ULL);
    assert(fake.clock_error==EIO);
    assert(((regs[GPFSEL1]>>FUNC_SHIFT)&7u)==0);
    puts("Temperature CRC/decode, boundary, invalid-input, MMIO-denial and clock-failure tests: PASS");
}
