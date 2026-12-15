/* TEST ONLY. Never deploy this file to the Pi project. */
#include "sensor/imu_sensor.h"
#include "sensor/temperature_sensor.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
struct TemperatureSensor { int dummy; };
static struct TemperatureSensor fake;
static int windows, reads;
static int fail(const char *name) {
    const char *v = getenv("PM_TEST_FAIL");
    return v && strcmp(v,name)==0;
}
int imu_sensor_open(const char *d,int *fd) {
    (void)d; *fd=-1; if (fail("imu-open")) return EIO;
    *fd=42; return 0;
}
int imu_sensor_read_window(int fd, ImuWindow *w) {
    (void)fd;
    if (fail("imu-read") && ++windows==3) return EIO;
    memset(w,0,sizeof(*w));
    w->combined_rms_g=fail("imu-nan") ? NAN : 0.001655;
    w->collection_s=2; return 0;
}
int imu_sensor_close(int fd) { (void)fd; return fail("imu-close") ? EIO : 0; }
int temperature_sensor_open(TemperatureSensor **s) {
    *s=NULL; if (fail("temp-open")) return ENODEV;
    *s=&fake; return 0;
}
int temperature_sensor_read_c(TemperatureSensor *s,double *c) {
    (void)s; *c=NAN;
    if (fail("temp-read") && ++reads==3) return EBADMSG;
    *c=fail("temp-nan") ? NAN : 26.6875; return 0;
}
int temperature_sensor_close(TemperatureSensor *s) {
    return s && fail("temp-close") ? EIO : 0;
}
