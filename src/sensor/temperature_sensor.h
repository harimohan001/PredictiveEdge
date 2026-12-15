#ifndef TEMPERATURE_SENSOR_H
#define TEMPERATURE_SENSOR_H

/* Single-owner, single DS18B20, externally powered at 3.3 V.
 * BCM2711 GPIO17 (physical pin 11) must be INPUT, pull NONE,
 * with a physical 4.7 kOhm pull-up to 3.3 V. Never run another
 * GPIO17/1-Wire program concurrently. Not a general GPIO driver.
 */
typedef struct TemperatureSensor TemperatureSensor;

/* 0 success, otherwise errno-style error. *out=NULL on failure. */
int temperature_sensor_open(TemperatureSensor **out);
/* Conversion-start BUSY observation, completion check and CRC.
 * Unconfirmed conversion start is rejected. *c=NAN on failure.
 * Cannot prove absence of a power reset during conversion.
 * At most three fresh conversion attempts; no stale-value fallback.
 */
int temperature_sensor_read_c(TemperatureSensor *sensor, double *c);
/* Releases to INPUT, unmaps and frees. NULL is allowed. */
int temperature_sensor_close(TemperatureSensor *sensor);

#endif
