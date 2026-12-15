#ifndef TIMESTAMP_H
#define TIMESTAMP_H

#include <stdbool.h>

/*
 * Read the monotonic clock in seconds.
 * Its starting point is unspecified.
 * Subtract two readings to measure elapsed time.
 * Returns false on failure.
 */
bool timestamp_monotonic_seconds(double *seconds);

#endif /* TIMESTAMP_H */
