#ifndef HEALTH_H
#define HEALTH_H
#include "../common/data_types.h"
#include "../runtime/config.h"
#define TREND_CAPACITY 64
typedef enum { HEALTH_NORMAL, HEALTH_WARNING_PENDING, HEALTH_WARNING, HEALTH_CRITICAL,
               HEALTH_SENSOR_ERROR, HEALTH_MONITOR_ERROR } Health;
typedef struct {
    SensorSample history[TREND_CAPACITY];
    unsigned count, warning_count, clear_count, trend_count, vibration_count, temperature_count;
    Health state;
} HealthModel;
typedef struct {
    Health health;
    bool valid, trend_ready, upward_trend;
    bool vibration_trend, temperature_trend;
    unsigned warning_count, clear_count, trend_count;
    double vibration_slope_per_min, temperature_slope_per_min;
    const char *reason;
} Assessment;
const char *health_name(Health);
void health_reset(HealthModel *);
Assessment health_update(HealthModel *,const Config *,const SensorSample *);
#endif
