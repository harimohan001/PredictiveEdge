#ifndef IMU_SENSOR_H
#define IMU_SENSOR_H

#define IMU_WINDOW_SAMPLES 200

typedef struct {
    double rms_x_g;
    double rms_y_g;
    double rms_z_g;
    double combined_rms_g;
    double collection_s;
} ImuWindow;

/*
 * Return 0 on success; otherwise return an error code.
 * On failure, *fd_out remains -1.
 */
int imu_sensor_open(const char *device, int *fd_out);

/*
 * Collect one FIFO window and calculate mean-removed RMS.
 * Output is usable only when this returns 0.
 */
int imu_sensor_read_window(int fd, ImuWindow *window);

/* Stop FIFO acquisition and close the device. */
int imu_sensor_close(int fd);

#endif /* IMU_SENSOR_H */
