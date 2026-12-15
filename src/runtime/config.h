#ifndef PM_CONFIG_H
#define PM_CONFIG_H
#include <stdbool.h>
#include <stddef.h>
typedef struct {
    bool hardware, temperature, enable_stop, require_rt, no_rt;
    size_t windows;
    unsigned prediction_ms, stale_ms, simulation_ms, gpio_timeout_ms;
    unsigned warning_confirm, clear_confirm, trend_window, trend_confirm;
    double warn_vibration, critical_vibration, warn_temperature, critical_temperature;
    double vibration_rise_per_min, temperature_rise_per_min;
    const char *output, *i2c_device, *lock_file, *scenario;
} Config;
void config_defaults(Config *);
/* 0 OK, 1 help, -1 invalid. */
int config_parse(Config *, int, char **);
void config_usage(const char *);
#endif
