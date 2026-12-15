#include "logger.h"

FILE *logger_open(const char *path)
{
    if (path == NULL) {
        return NULL;
    }

    /* Creates the file or overwrites an existing log. */
    FILE *log = fopen(path, "w");

    if (log == NULL) {
        return NULL;
    }

    if (fprintf(log,
                "sample,elapsed_s,temperature_c,"
                "vibration_rms_g,status\n") < 0 ||
        fflush(log) != 0) {
        fclose(log);
        return NULL;
    }

    return log;
}

bool logger_write(FILE *log,
                  size_t sample_number,
                  const SensorSample *sample,
                  const char *status)
{
    if (log == NULL || sample == NULL || status == NULL) {
        return false;
    }

    if (fprintf(log, "%zu,%.3f,%.1f,%.2f,%s\n",
                sample_number,
                sample->elapsed_s,
                sample->temperature_c,
                sample->vibration_rms_g,
                status) < 0) {
        return false;
    }

    return fflush(log) == 0;
}

bool logger_close(FILE *log)
{
    if (log == NULL) {
        return false;
    }

    return fclose(log) == 0;
}
