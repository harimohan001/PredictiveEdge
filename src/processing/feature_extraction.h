#ifndef FEATURE_EXTRACTION_H
#define FEATURE_EXTRACTION_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Calculate RMS of mean-removed acceleration.
 * Input and output units: g.
 * Requires at least two finite samples.
 */
bool feature_vibration_rms_g(const double *acceleration_g,
                             size_t count,
                             double *rms_g);

#endif /* FEATURE_EXTRACTION_H */
