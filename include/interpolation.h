#ifndef SIMPLE_PLAYBACK_INTERPOLATION_H
#define SIMPLE_PLAYBACK_INTERPOLATION_H

#include <cinttypes>
#include <math.h>

enum ResampleInterpolationType {
    resampleinterpolation_none = 1,
    resampleinterpolation_linear = 2,
    resampleinterpolation_quadratic = 3,
};

struct InterpolationData {
    uint32_t x;
    int16_t y;
};

// Lagrange polynomial interpolation
inline int16_t interpolate(InterpolationData *f, double xi, int n) {
    double result = 0.0;
    for (int i = 0; i < n; i++) {
        double term = f[i].y;
        for (int j = 0; j < n; j++) {
            if (j != i)
                term = term * (xi - double(f[j].x)) / (f[i].x - double(f[j].x));
        }
        result += term;
    }

    int32_t untruncated = round(result);
    if (untruncated < -32768) return -32768;
    if (untruncated > 32767) return 32767;
    return untruncated;
}

inline int16_t fastinterpolate(int16_t d1, int16_t d2, int16_t d3, int16_t d4, float x) {
    float x_1 = x * 1000.0;
    float x_2 = x_1 * x_1;
    float x_3 = x_2 * x_1;

    int32_t result =
           d1 * (x_3 - 6000 * x_2  + 11000000 * x_1 - 6000000000) / -6000000000
         + d2 * (x_3 - 5000 * x_2  +  6000000 * x_1             ) /  2000000000
         + d3 * (x_3 - 4000 * x_2  +  3000000 * x_1             ) / -2000000000
         + d4 * (x_3 - 3000 * x_2  +  2000000 * x_1             ) /  6000000000;

    if (result < -32768) return -32768;
    if (result > 32767) return 32767;
    return result;
}

#endif
