#ifndef SENSOR_SIM_H
#define SENSOR_SIM_H

#include <stddef.h>
#include <stdbool.h>
#include "../common/data_types.h"

/* Number of samples available in the simulation. */
size_t sensor_sim_count(const char *scenario);

/*
 * Copy the indexed sample into *sample.
 * Return false if the index or output pointer is invalid.
 */
bool sensor_sim_read(const char *scenario, size_t index, SensorSample *sample);

#endif /* SENSOR_SIM_H */
