#include "feature_extraction.h"
#include <math.h>

bool feature_vibration_rms_g(const double *acceleration_g,
                             size_t count,
                             double *rms_g)
{
    if (acceleration_g == NULL ||
        rms_g == NULL ||
        count < 2) {
        return false;
    }

    double sum = 0.0;

    for (size_t i = 0; i < count; ++i) {
        if (!isfinite(acceleration_g[i])) {
            return false;
        }

        sum += acceleration_g[i];
    }

    if (!isfinite(sum)) {
        return false;
    }

    const double mean = sum / (double)count;
    double squared_sum = 0.0;

    for (size_t i = 0; i < count; ++i) {
        const double centered = acceleration_g[i] - mean;
        squared_sum += centered * centered;
    }

    const double value = sqrt(squared_sum / (double)count);

    if (!isfinite(value)) {
        return false;
    }

    *rms_g = value;
    return true;
}
