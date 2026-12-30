#ifndef COSINE_FIT_H
#define COSINE_FIT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
    double x, y;
    size_t input_order;
} CosineFitPoint;

typedef struct
{
    double offset, cosine, sine, mse;
} CosineFit;

double cosine_fit_phase_angle(double x_value, double origin, double period);
double cosine_fit_value(const CosineFit* fit, double angle);
int cosine_fit_fixed_period(const CosineFitPoint* points,
                            size_t count,
                            double period,
                            CosineFit* fit);
int cosine_fit_search_period(const CosineFitPoint* points,
                             size_t count,
                             double* period);
int cosine_fit_read_points(CosineFitPoint** points, size_t* count);

#ifdef __cplusplus
}
#endif

#endif
