#include "cosine_fit.h"
#include "cosine_fit_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define COSINE_FIT_TERMS 3
#define COSINE_FIT_PIVOT_TOLERANCE 1e-12
#define COSINE_FIT_GOLDEN_ITERATIONS 80

static const double TWO_PI = 2.0 * 3.14159265358979323846;
static const double INVERSE_GOLDEN_RATIO = 0.6180339887498949;
static const double GAPS_PER_MIN_PERIOD = 2.0;
static const double SPANS_PER_MAX_PERIOD = 10.0;
static const double SAMPLES_PER_CYCLE = 8.0;
static const double MAX_STEPS = 100000.0;

static long iteration_count;

/** @file
 * @brief Least-squares cosine fitting, period search, and point ordering.
 */

double cosine_fit_phase_angle(double x_value, double origin, double period)
{
    return TWO_PI * ((x_value - origin) / period);
}

double cosine_fit_value(const CosineFit* fit, double angle)
{
    return fit->offset + (fit->cosine * cos(angle)) + (fit->sine * sin(angle));
}

/** @brief Sort comparator for points in ascending x order. */
static int compare_points(const void* lhs, const void* rhs)
{
    const CosineFitPoint* left = lhs;
    const CosineFitPoint* right = rhs;
    return (left->x > right->x) - (left->x < right->x);
}

/** @brief Sort comparator for doubles in ascending numeric order. */
static int compare_doubles(const void* lhs, const void* rhs)
{
    double left = *(const double*)lhs;
    double right = *(const double*)rhs;
    return (left > right) - (left < right);
}

/** @brief Sort comparator for points in original input order. */
static int compare_input_order(const void* lhs, const void* rhs)
{
    const CosineFitPoint* left = lhs;
    const CosineFitPoint* right = rhs;
    return (left->input_order > right->input_order) -
           (left->input_order < right->input_order);
}

/**
 * @brief Accumulates the normalized normal equations for a fixed period.
 * @param points Samples sorted by x.
 * @param count Number of samples.
 * @param period Model period.
 * @param matrix Augmented matrix to accumulate into; must start at zero.
 */
static void build_normal_equations(const CosineFitPoint* points,
                                   size_t count,
                                   double period,
                                   double matrix[COSINE_FIT_TERMS][COSINE_FIT_TERMS + 1])
{
    for (size_t i = 0; i < count; ++i)
    {
        double angle =
            cosine_fit_phase_angle(points[i].x, points[0].x, period);
        double basis[COSINE_FIT_TERMS] = {1.0, cos(angle), sin(angle)};
        for (int row = 0; row < COSINE_FIT_TERMS; ++row)
        {
            for (int col = 0; col < COSINE_FIT_TERMS; ++col)
            {
                matrix[row][col] += basis[row] * basis[col] / (double)count;
            }
            matrix[row][COSINE_FIT_TERMS] +=
                basis[row] * points[i].y / (double)count;
        }
    }
}

/**
 * @brief Selects and swaps the largest available pivot in one matrix column.
 * @param matrix Augmented normal-equation matrix.
 * @param col Column being processed.
 * @return Nonzero when a finite, usable pivot is found.
 */
static int select_pivot(double matrix[COSINE_FIT_TERMS][COSINE_FIT_TERMS + 1],
                        int col)
{
    int pivot = col;
    for (int row = col + 1; row < COSINE_FIT_TERMS; ++row)
    {
        if (fabs(matrix[row][col]) > fabs(matrix[pivot][col]))
        {
            pivot = row;
        }
    }
    if (!isfinite(matrix[pivot][col]) ||
        fabs(matrix[pivot][col]) < COSINE_FIT_PIVOT_TOLERANCE)
    {
        return 0;
    }
    for (int k = col; k <= COSINE_FIT_TERMS; ++k)
    {
        double tmp = matrix[col][k];
        matrix[col][k] = matrix[pivot][k];
        matrix[pivot][k] = tmp;
    }
    return 1;
}

/**
 * @brief Solves the augmented three-term normal equations in place.
 * @param matrix Matrix whose final column contains the right-hand side.
 * @return Nonzero if elimination succeeds with usable pivots.
 */
static int solve(double matrix[COSINE_FIT_TERMS][COSINE_FIT_TERMS + 1])
{
    for (int col = 0; col < COSINE_FIT_TERMS; ++col)
    {
        if (!select_pivot(matrix, col))
        {
            return 0;
        }
        double divisor = matrix[col][col];
        for (int k = col; k <= COSINE_FIT_TERMS; ++k)
        {
            matrix[col][k] /= divisor;
        }
        for (int row = 0; row < COSINE_FIT_TERMS; ++row)
        {
            if (row == col)
            {
                continue;
            }
            double factor = matrix[row][col];
            for (int k = col; k <= COSINE_FIT_TERMS; ++k)
            {
                matrix[row][k] -= factor * matrix[col][k];
            }
        }
    }
    return 1;
}

int cosine_fit_fixed_period(const CosineFitPoint* points,
                            size_t count,
                            double period,
                            CosineFit* fit)
{
    double matrix[COSINE_FIT_TERMS][COSINE_FIT_TERMS + 1] = {{0}};
    build_normal_equations(points, count, period, matrix);
    iteration_count++;
    if (!solve(matrix))
    {
        return 0;
    }
    fit->offset = matrix[0][COSINE_FIT_TERMS];
    fit->cosine = matrix[1][COSINE_FIT_TERMS];
    fit->sine = matrix[2][COSINE_FIT_TERMS];
    fit->mse = 0;
    for (size_t i = 0; i < count; ++i)
    {
        double angle =
            cosine_fit_phase_angle(points[i].x, points[0].x, period);
        double residual =
            points[i].y -
            cosine_fit_value(fit, angle);
        fit->mse += residual * residual / (double)count;
    }
    return isfinite(fit->mse) && isfinite(fit->offset) &&
           isfinite(fit->cosine) && isfinite(fit->sine);
}

/**
 * @brief Evaluates fitting error at one period, returning infinity on failure.
 * @param points Samples sorted by x.
 * @param count Number of samples.
 * @param period Candidate period.
 * @return Mean squared error, or infinity if the fit cannot be calculated.
 */
static double error_at(const CosineFitPoint* points,
                       size_t count,
                       double period)
{
    CosineFit fit;
    return cosine_fit_fixed_period(points, count, period, &fit) ? fit.mse
                                                                : (double)INFINITY;
}

/**
 * @brief Computes the median positive spacing between sorted x values.
 * @param points Samples sorted by x.
 * @param count Number of samples.
 * @param median Receives the median spacing.
 * @return Nonzero on success; zero for invalid range or allocation failure.
 */
static int median_x_gap(const CosineFitPoint* points,
                        size_t count,
                        double* median)
{
    double* gaps = malloc((count - 1) * sizeof(*gaps));
    if (!gaps)
    {
        (void)fprintf(stderr, "Out of memory.\n");
        return 0;
    }
    size_t ngaps = 0;
    for (size_t i = 1; i < count; ++i)
    {
        double gap = points[i].x - points[i - 1].x;
        if (gap > 0)
        {
            gaps[ngaps++] = gap;
        }
    }
    if (!ngaps || !isfinite(points[count - 1].x - points[0].x))
    {
        (void)fprintf(stderr,
                      "Input must have a finite, nonzero x range.\n");
        free(gaps);
        return 0;
    }
    qsort(gaps, ngaps, sizeof(*gaps), compare_doubles);
    *median = gaps[ngaps / 2];
    free(gaps);
    return 1;
}

/**
 * @brief Refines a candidate period interval using golden-section search.
 * @param points Samples sorted by x.
 * @param count Number of samples.
 * @param left Left period boundary.
 * @param right Right period boundary.
 * @param best_period Best sampled period.
 * @param best_error Error for the best sampled period.
 * @return Lowest-error period encountered.
 */
static double refine_period(const CosineFitPoint* points,
                            size_t count,
                            double left,
                            double right,
                            double best_period,
                            double best_error)
{
    double inner_left =
        right - (INVERSE_GOLDEN_RATIO * (right - left));
    double inner_right =
        left + (INVERSE_GOLDEN_RATIO * (right - left));
    double error_left = error_at(points, count, inner_left);
    double error_right = error_at(points, count, inner_right);
    for (int i = 0; i < COSINE_FIT_GOLDEN_ITERATIONS; ++i)
    {
        if (error_left < error_right)
        {
            right = inner_right;
            inner_right = inner_left;
            error_right = error_left;
            inner_left =
                right - (INVERSE_GOLDEN_RATIO * (right - left));
            error_left = error_at(points, count, inner_left);
        }
        else
        {
            left = inner_left;
            inner_left = inner_right;
            error_left = error_right;
            inner_right =
                left + (INVERSE_GOLDEN_RATIO * (right - left));
            error_right = error_at(points, count, inner_right);
        }
    }
    if (error_left < best_error)
    {
        best_error = error_left;
        best_period = inner_left;
    }
    return error_right < best_error ? inner_right : best_period;
}

int cosine_fit_search_period(const CosineFitPoint* points,
                             size_t count,
                             double* result)
{
    double median_gap;
    if (!median_x_gap(points, count, &median_gap))
    {
        return 0;
    }
    double span = points[count - 1].x - points[0].x;
    double min_period = GAPS_PER_MIN_PERIOD * median_gap;
    double max_period = SPANS_PER_MAX_PERIOD * span;
    double min_cycles = span / max_period;
    double max_cycles = span / min_period;
    double steps_needed =
        ceil((max_cycles - min_cycles) * SAMPLES_PER_CYCLE);
    if (!(min_period > 0) || !isfinite(max_period) ||
        !(max_period > min_period) || !isfinite(steps_needed) ||
        steps_needed > MAX_STEPS)
    {
        (void)fprintf(
            stderr,
            "Cannot search the automatic period range for these x values.\n");
        return 0;
    }

    double bounded_steps = fmax(1.0, steps_needed);
    int steps = (int)bounded_steps;
    double cycle_step = (max_cycles - min_cycles) / steps;
    double best_period = max_period;
    double best_error = INFINITY;
    int best_index = 0;
    for (int i = 0; i <= steps; ++i)
    {
        double period = span / (min_cycles + (i * cycle_step));
        double error = error_at(points, count, period);
        if (error < best_error)
        {
            best_error = error;
            best_period = period;
            best_index = i;
        }
    }
    if (!isfinite(best_error))
    {
        (void)fprintf(stderr, "Could not fit a cosine to the input.\n");
        return 0;
    }

    double left =
        span / (min_cycles + (fmin(steps, best_index + 1) * cycle_step));
    double right =
        span / (min_cycles + (fmax(0, best_index - 1) * cycle_step));
    *result =
        refine_period(points, count, left, right, best_period, best_error);
    return 1;
}

/** @brief Sorts points by increasing x coordinate. */
void cosine_fit_sort_by_x(CosineFitPoint* points, size_t count)
{
    qsort(points, count, sizeof(*points), compare_points);
}

/** @brief Restores points to their original input order. */
void cosine_fit_sort_by_input_order(CosineFitPoint* points, size_t count)
{
    qsort(points, count, sizeof(*points), compare_input_order);
}

/** @brief Returns the number of fixed-period fit attempts so far. */
long cosine_fit_iteration_count(void)
{
    return iteration_count;
}

/** @brief Resets the fixed-period fit attempt counter. */
void cosine_fit_reset_iteration_count(void)
{
    iteration_count = 0;
}
