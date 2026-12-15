#ifndef LOGGER_H
#define LOGGER_H

#include <stdio.h>
#include <stdbool.h>
#include <stddef.h>
#include "../common/data_types.h"

/* Open a new CSV log. Returns NULL on failure. */
FILE *logger_open(const char *path);

/* Write one sample. Returns true on success. */
bool logger_write(FILE *log,
                  size_t sample_number,
                  const SensorSample *sample,
                  const char *status);

/* Close the log. Returns true on success. */
bool logger_close(FILE *log);

#endif /* LOGGER_H */
