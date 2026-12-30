#ifndef COSINE_FIT_H
#define COSINE_FIT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief An observed x/y sample and its original input position.
 */
typedef struct
{
    /** @brief Independent variable. */
    double x, y;
    /** @brief Zero-based position in the input sequence. */
    size_t input_order;
} CosineFitPoint;

/**
 * @brief Coefficients and mean squared error of a cosine fit.
 *
 * The model uses offset + cosine*cos(angle) + sine*sin(angle).
 */
typedef struct
{
    /** @brief Constant term in the fitted model. */
    double offset, cosine, sine, mse;
} CosineFit;

/**
 * @brief Converts an x coordinate to the model's phase angle.
 * @param x_value Coordinate to convert.
 * @param origin Coordinate corresponding to zero phase.
 * @param period Positive model period in x units.
 * @return Phase angle in radians.
 */
double cosine_fit_phase_angle(double x_value, double origin, double period);

/**
 * @brief Evaluates a fitted cosine model at a phase angle.
 * @param fit Fitted coefficients.
 * @param angle Phase angle in radians.
 * @return Model y value.
 */
double cosine_fit_value(const CosineFit* fit, double angle);

/**
 * @brief Fits the model coefficients for a specified period.
 * @param points Samples sorted by x coordinate.
 * @param count Number of samples.
 * @param period Positive period in x units.
 * @param fit Receives coefficients and mean squared error.
 * @return Nonzero on success; zero if the fit system or result is invalid.
 */
int cosine_fit_fixed_period(const CosineFitPoint* points,
                            size_t count,
                            double period,
                            CosineFit* fit);

/**
 * @brief Finds a period that minimizes the fitting error.
 *
 * The search uses the median positive x spacing to define its lower bound and
 * the total x span to define its upper bound, then samples and refines the
 * candidate with the lowest error. The points must be sorted by x.
 *
 * @param points Samples sorted by x coordinate.
 * @param count Number of samples.
 * @param result Receives the selected period in x units.
 * @return Nonzero on success; zero if the range or fit is invalid.
 */
int cosine_fit_search_period(const CosineFitPoint* points,
                             size_t count,
                             double* result);

/**
 * @brief Reads finite x/y pairs from standard input.
 * @param points Receives a dynamically allocated point array.
 * @param count Receives the number of points read.
 * @return Nonzero on success; zero for malformed, insufficient, or
 *         unallocatable input. The caller owns and must free the array.
 */
int cosine_fit_read_points(CosineFitPoint** points, size_t* count);

#ifdef __cplusplus
}
#endif

#endif
