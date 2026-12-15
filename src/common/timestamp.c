#include "timestamp.h"
#include <stddef.h>
#include <time.h>

bool timestamp_monotonic_seconds(double *seconds)
{
    if (seconds == NULL) {
        return false;
    }

    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return false;
    }

    *seconds = (double)now.tv_sec +
               (double)now.tv_nsec / 1000000000.0;

    return true;
}
