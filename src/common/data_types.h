#ifndef DATA_TYPES_H
#define DATA_TYPES_H

/* One monitoring sample.
 * Supplied by simulation or a completed hardware window.
 * Temperature may be NAN in explicitly selected IMU-only mode.
 * Hardware vibration is combined three-axis, mean-removed RMS.
 */
typedef struct {
    double temperature_c;
    double vibration_rms_g;
    double elapsed_s;
    double monotonic_s; /* acquisition completion, CLOCK_MONOTONIC */
} SensorSample;
#endif /* DATA_TYPES_H */
