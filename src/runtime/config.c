#include "config.h"
#include "../sensor/sensor_sim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>
void config_defaults(Config *c) {
    *c=(Config){.windows=5,.prediction_ms=1000,.stale_ms=10000,.simulation_ms=1000,
        .gpio_timeout_ms=1000,.warning_confirm=3,.clear_confirm=3,.trend_window=5,.trend_confirm=3,
        .warn_vibration=.026,.critical_vibration=.035,.warn_temperature=32,.critical_temperature=35,
        .vibration_rise_per_min=.002,.temperature_rise_per_min=.5,
        .scenario="legacy",.i2c_device="/dev/i2c1",.lock_file="/tmp/PredictiveMaintenance.lock"};
}
static int uint_value(const char *s,unsigned lo,unsigned hi,unsigned *out) {
    char *e; errno=0;
    if (!s || *s<'0' || *s>'9') return -1;
    unsigned long n=strtoul(s,&e,10);
    if(errno || *e || n<lo || n>hi) return -1;
    *out=(unsigned)n; return 0;
}
static int real_value(const char *s,double *out) {
    char *e; errno=0; if(!s || !*s) return -1;
    double n=strtod(s,&e); if(errno || *e || !isfinite(n)) return -1;
    *out=n;return 0;
}
void config_usage(const char *p) {
    printf("Usage: %s [--simulation | --hardware | --imu-only] [options]\n"
      "  --windows N                  1..1000 hardware windows (default 5)\n"
      "  --scenario NAME              simulation only: legacy, normal, vibration-rise, temperature-rise,\n"
      "                               transient-spike, warning-recovery, critical, sensor-error\n"
      "  --output PATH                NEW writable CSV filename\n"
      "  --i2c-device PATH            default /dev/i2c1; configure driver separately\n"
      "  --enable-motor-stop          REAL hardware stop requests on GPIO27/22\n"
      "                               no auto-start/restart, no physical feedback\n"
      "  --warn-vibration G           default 0.026\n"
      "  --critical-vibration G       default 0.035 (inclusive)\n"
      "  --warn-temperature C         default 32\n"
      "  --critical-temperature C     default 35 (inclusive)\n"
      "  --warning-confirm N          default 3 consecutive windows\n"
      "  --clear-confirm N            default 3 below-warning windows\n"
      "  --trend-window N             3..64, default 5\n"
      "  --trend-confirm N            default 3 consecutive upward-trend decisions\n"
      "  --vibration-rise-per-min G   default 0.002 g/min\n"
      "  --temperature-rise-per-min C default 0.5 C/min\n"
      "  --prediction-period-ms N     default 1000, monotonic absolute timer\n"
      "  --stale-ms N                 default 10000; startup/fresh-data budget\n"
      "  --simulation-period-ms N     default 1000; synthetic source only\n"
      "  --gpio-timeout-ms N          default 1000 PER stop command\n"
      "  --require-rt                 fail if requested RR priorities unavailable\n"
      "  --no-rt                      explicitly use inherited scheduling\n"
      "  --lock-file PATH             default /tmp/PredictiveMaintenance.lock\n"
      "  --help\n"
      "Default: SIMULATION, no GPIO actions. All health limits are EXPERIMENTAL.\n"
      "No remaining-life or mechanical-fault prediction is claimed.\n",p);
}
int config_parse(Config *c,int argc,char **argv) {
    bool mode=false, windows=false, scenario=false;
    for(int i=1;i<argc;i++) {
        const char *a=argv[i];
        if(!strcmp(a,"--help")) return 1;
        if(!strcmp(a,"--hardware") || !strcmp(a,"--imu-only") || !strcmp(a,"--simulation")) {
            if(mode) return -1;
            mode=true; c->hardware=strcmp(a,"--simulation")!=0;
            c->temperature=strcmp(a,"--imu-only")!=0; continue;
        }
        if(!strcmp(a,"--enable-motor-stop")) {c->enable_stop=true;continue;}
        if(!strcmp(a,"--require-rt")) {c->require_rt=true;continue;}
        if(!strcmp(a,"--no-rt")) {c->no_rt=true;continue;}
        if(i+1>=argc || !argv[i+1][0]) return -1;
        const char *v=argv[++i]; unsigned n;
        if(!strcmp(a,"--output")) c->output=v;
        else if(!strcmp(a,"--scenario")) {c->scenario=v;scenario=true;}
        else if(!strcmp(a,"--i2c-device")) c->i2c_device=v;
        else if(!strcmp(a,"--lock-file")) c->lock_file=v;
        else if(!strcmp(a,"--windows")) {
            if(uint_value(v,1,1000,&n)) return -1;
            c->windows=n;windows=true;
        }
#define UINT_OPTION(name,field,lo,hi) else if(!strcmp(a,name)) {if(uint_value(v,lo,hi,&c->field)) return -1;}
        UINT_OPTION("--prediction-period-ms",prediction_ms,10,10000)
        UINT_OPTION("--stale-ms",stale_ms,100,120000)
        UINT_OPTION("--simulation-period-ms",simulation_ms,10,10000)
        UINT_OPTION("--gpio-timeout-ms",gpio_timeout_ms,100,5000)
        UINT_OPTION("--warning-confirm",warning_confirm,1,1000)
        UINT_OPTION("--clear-confirm",clear_confirm,1,1000)
        UINT_OPTION("--trend-window",trend_window,3,64)
        UINT_OPTION("--trend-confirm",trend_confirm,1,1000)
#undef UINT_OPTION
#define REAL_OPTION(name,field) else if(!strcmp(a,name)) {if(real_value(v,&c->field)) return -1;}
        REAL_OPTION("--warn-vibration",warn_vibration)
        REAL_OPTION("--critical-vibration",critical_vibration)
        REAL_OPTION("--warn-temperature",warn_temperature)
        REAL_OPTION("--critical-temperature",critical_temperature)
        REAL_OPTION("--vibration-rise-per-min",vibration_rise_per_min)
        REAL_OPTION("--temperature-rise-per-min",temperature_rise_per_min)
#undef REAL_OPTION
        else return -1;
    }
    if(!c->hardware) c->temperature=true;
    if(!sensor_sim_count(c->scenario) || (scenario && c->hardware) || (windows && !c->hardware) || (c->enable_stop && (!c->hardware || !c->temperature)) ||
       (c->no_rt && c->require_rt) || c->stale_ms<=2*c->prediction_ms ||
       c->warn_vibration<=0 || c->critical_vibration<=c->warn_vibration ||
       c->warn_temperature < -55 || c->critical_temperature>125 ||
       c->critical_temperature<=c->warn_temperature ||
       c->vibration_rise_per_min<=0 || c->temperature_rise_per_min<=0) return -1;
    return 0;
}
