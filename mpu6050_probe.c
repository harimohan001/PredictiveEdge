#include <stdio.h>
#include <string.h>

#include "src/sensor/imu_sensor.h"

int main(void)
{
    int fd;
    int error = imu_sensor_open("/dev/i2c1", &fd);

    if (error != 0) {
        fprintf(stderr, "IMU open failed: %s (%d)\n",
                strerror(error), error);
        return 1;
    }

    puts("Keep sensor still. Testing reusable FIFO module...");
    fflush(stdout);

    ImuWindow window;
    error = imu_sensor_read_window(fd, &window);

    int close_error = imu_sensor_close(fd);

    if (error != 0) {
        fprintf(stderr, "Window failed: %s (%d)\n",
                strerror(error), error);
        return 1;
    }

    if (close_error != 0) {
        fprintf(stderr, "IMU cleanup failed: %s (%d)\n",
                strerror(close_error), close_error);
        return 1;
    }

    printf("Samples: %d\n", IMU_WINDOW_SAMPLES);
    printf("Collection duration: %.3f s\n",
           window.collection_s);

    printf("RMS: X=%.6f Y=%.6f Z=%.6f g\n",
           window.rms_x_g,
           window.rms_y_g,
           window.rms_z_g);

    printf("Combined RMS: %.6f g\n",
           window.combined_rms_g);

    puts("Reusable module test complete. No health classification.");
    return 0;
}
