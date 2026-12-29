#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "parseutil.h"

static const double TWO_PI = 2.0 * 3.14159265358979323846;
static const double PIVOT_TOLERANCE = 1e-12;
static const double INVERSE_GOLDEN_RATIO = 0.6180339887498949;
static const double GAPS_PER_MIN_PERIOD = 2.0;
static const double SPANS_PER_MAX_PERIOD = 10.0;
static const double SAMPLES_PER_CYCLE = 8.0;
static const double MAX_STEPS = 100000.0;

static long iter = 0;
enum
{
    TERMS = 3, /* offset, cosine, sine */
    MIN_POINTS = 4,
    INITIAL_CAPACITY = 128,
    GOLDEN_ITERATIONS = 80,
    TOKEN_SIZE = 256
};

typedef struct
{
    double x, y;
    size_t input_order;
} Point;

typedef struct
{
    double offset, cosine, sine, mse;
} Fit;

/**
 * @brief Compares points by their x coordinate for ascending sorting.
 * @param lhs Pointer to the left Point.
 * @param rhs Pointer to the right Point.
 * @return Negative when lhs precedes rhs, positive when lhs follows rhs, or zero for equal values.
 */
static int compare_points(const void* lhs, const void* rhs)
{
    const Point* left = lhs;
    const Point* right = rhs;
    return (left->x > right->x) - (left->x < right->x);
}

/**
 * @brief Compares two double values for ascending sorting.
 * @param lhs Pointer to the left double.
 * @param rhs Pointer to the right double.
 * @return Negative when lhs precedes rhs, positive when lhs follows rhs, or zero for equal values.
 */
static int compare_doubles(const void* lhs, const void* rhs)
{
    double left = *(const double*)lhs;
    double right = *(const double*)rhs;
    return (left > right) - (left < right);
}

/**
 * @brief Compares points by their original input position.
 * @param lhs Pointer to the left Point.
 * @param rhs Pointer to the right Point.
 * @return Negative when lhs precedes rhs, positive when lhs follows rhs, or zero for equal
 * positions.
 */
static int compare_input_order(const void* lhs, const void* rhs)
{
    const Point* left = lhs;
    const Point* right = rhs;
    return (left->input_order > right->input_order) - (left->input_order < right->input_order);
}

/**
 * @brief Calculates the model angle for an x value.
 * @param x_value x-coordinate to convert to a phase angle.
 * @param origin x-coordinate used as the phase origin.
 * @param period Period of the cosine model.
 * @return Phase angle in radians.
 */
static double phase_angle(double x_value, double origin, double period)
{
    return TWO_PI * ((x_value - origin) / period);
}

/**
 * @brief Builds the normal equations for a least-squares fit at a fixed period.
 * @param points Sorted points to use as observations.
 * @param count Number of points in the array.
 * @param period Fixed period of the cosine basis.
 * @param matrix Augmented matrix to receive the accumulated normal equations.
 */
static void build_normal_equations(const Point* points,
                                   size_t count,
                                   double period,
                                   double matrix[TERMS][TERMS + 1])
{
    for (size_t i = 0; i < count; ++i)
    {
        double angle = phase_angle(points[i].x, points[0].x, period);
        double basis[TERMS] = {1.0, cos(angle), sin(angle)};
        for (int row = 0; row < TERMS; ++row)
        {
            for (int col = 0; col < TERMS; ++col)
            {
                matrix[row][col] += basis[row] * basis[col] / (double)count;
            }
            matrix[row][TERMS] += basis[row] * points[i].y / (double)count;
        }
    }
}

/**
 * @brief Moves the largest remaining pivot into the current column.
 * @param matrix Augmented normal-equation matrix.
 * @param col Column currently being eliminated.
 * @return 1 if the pivot is usable, or 0 if the system is singular or unstable.
 */
static int select_pivot(double matrix[TERMS][TERMS + 1], int col)
{
    int pivot = col;
    for (int row = col + 1; row < TERMS; ++row)
    {
        if (fabs(matrix[row][col]) > fabs(matrix[pivot][col]))
        {
            pivot = row;
        }
    }
    if (!isfinite(matrix[pivot][col]) || fabs(matrix[pivot][col]) < PIVOT_TOLERANCE)
    {
        return 0;
    }
    for (int k = col; k <= TERMS; ++k)
    {
        double tmp = matrix[col][k];
        matrix[col][k] = matrix[pivot][k];
        matrix[pivot][k] = tmp;
    }
    return 1;
}

/**
 * @brief Solves the augmented normal equations with Gauss-Jordan elimination.
 * @param matrix Augmented matrix to solve in place.
 * @return 1 if the system has a finite solution, or 0 if it is singular or unstable.
 *
 * The fitted coefficients are left in the final matrix column.
 */
static int solve(double matrix[TERMS][TERMS + 1])
{
    for (int col = 0; col < TERMS; ++col)
    {
        if (!select_pivot(matrix, col))
        {
            return 0;
        }
        double divisor = matrix[col][col];
        for (int k = col; k <= TERMS; ++k)
        {
            matrix[col][k] /= divisor;
        }
        for (int row = 0; row < TERMS; ++row)
        {
            if (row == col)
            {
                continue;
            }
            double factor = matrix[row][col];
            for (int k = col; k <= TERMS; ++k)
            {
                matrix[row][k] -= factor * matrix[col][k];
            }
        }
    }
    return 1;
}

/**
 * @brief Evaluates the fitted cosine model at a phase angle.
 * @param fit Fitted model coefficients.
 * @param angle Phase angle in radians.
 * @return Model value for the supplied angle.
 */
static double fitted_value(const Fit* fit, double angle)
{
    return fit->offset + (fit->cosine * cos(angle)) + (fit->sine * sin(angle));
}

/**
 * @brief Fits the offset, cosine, and sine coefficients for one fixed period.
 * @param points Sorted observation points.
 * @param count Number of observations.
 * @param period Fixed period of the cosine model.
 * @param fit Destination for coefficients and mean squared error.
 * @return 1 on success, or 0 if the system or fitted result is invalid.
 */
static int fit_period(const Point* points, size_t count, double period, Fit* fit)
{
    double matrix[TERMS][TERMS + 1] = {{0}};
    build_normal_equations(points, count, period, matrix);
    iter++;
    if (!solve(matrix))
    {
        return 0;
    }
    fit->offset = matrix[0][TERMS];
    fit->cosine = matrix[1][TERMS];
    fit->sine = matrix[2][TERMS];
    fit->mse = 0;
    for (size_t i = 0; i < count; ++i)
    {
        double angle = phase_angle(points[i].x, points[0].x, period);
        double residual =
            points[i].y - fit->offset - (fit->cosine * cos(angle)) - (fit->sine * sin(angle));
        fit->mse += residual * residual / (double)count;
    }
    return isfinite(fit->mse) && isfinite(fit->offset) && isfinite(fit->cosine) &&
           isfinite(fit->sine);
}

/**
 * @brief Calculates the mean squared error for a fixed period.
 * @param points Sorted observation points.
 * @param count Number of observations.
 * @param period Fixed period to evaluate.
 * @return Mean squared error, or infinity if the fit is invalid.
 */
static double error_at(const Point* points, size_t count, double period)
{
    Fit fit;
    return fit_period(points, count, period, &fit) ? fit.mse : INFINITY;
}

/**
 * @brief Reads and validates one numeric token from standard input.
 * @param value Destination for the parsed number.
 * @return 1 for a number, 0 at end of input, or -1 for invalid input.
 */
static int read_number(double* value)
{
    char token[TOKEN_SIZE];
    if (scanf("%255s", token) != 1)
    {
        return ferror(stdin) ? -1 : 0;
    }
    if (strlen(token) == TOKEN_SIZE - 1 || parse_double(token, value) != 0)
    {
        return -1;
    }
    return 1;
}

/**
 * @brief Adds a point to the dynamically allocated input array.
 * @param points Pointer to the current point array.
 * @param count Pointer to the current point count.
 * @param capacity Pointer to the allocated point capacity.
 * @param point Point to append.
 * @return 1 on success, or 0 if the array cannot grow or allocation fails.
 */
static int append_point(Point** points, size_t* count, size_t* capacity, Point point)
{
    if (*count == *capacity)
    {
        size_t next = *capacity ? *capacity * 2 : INITIAL_CAPACITY;
        if (next < *capacity || next > (size_t)-1 / sizeof(**points))
        {
            (void)fprintf(stderr, "Too many input points.\n");
            return 0;
        }
        Point* tmp = realloc(*points, next * sizeof(**points));
        if (!tmp)
        {
            (void)fprintf(stderr, "Out of memory.\n");
            return 0;
        }
        *points = tmp;
        *capacity = next;
    }
    point.input_order = *count;
    (*points)[(*count)++] = point;
    return 1;
}

/**
 * @brief Reads at least four finite x/y pairs from standard input.
 * @param points Pointer to receive the dynamically allocated point array.
 * @param count Pointer to receive the number of input points.
 * @return 1 on success, or 0 for malformed or insufficient input.
 *
 * The caller remains responsible for freeing *points, including after failure.
 */
static int read_points(Point** points, size_t* count)
{
    size_t capacity = 0;
    Point point = {0};
    int status;
    while ((status = read_number(&point.x)) == 1)
    {
        if (read_number(&point.y) != 1)
        {
            status = -1;
            break;
        }
        if (!isfinite(point.x) || !isfinite(point.y))
        {
            (void)fprintf(stderr, "Input values must be finite.\n");
            return 0;
        }
        if (!append_point(points, count, &capacity, point))
        {
            return 0;
        }
    }
    if (status != 0)
    {
        (void)fprintf(stderr, "Expected pairs of numbers on stdin.\n");
        return 0;
    }
    if (*count < MIN_POINTS)
    {
        (void)fprintf(stderr, "At least four points are required.\n");
        return 0;
    }
    return 1;
}

/**
 * @brief Calculates the median spacing between distinct, sorted x values.
 * @param points Sorted points used to calculate x gaps.
 * @param count Number of points.
 * @param median Destination for the median gap.
 * @return 1 on success, or 0 if the input range or allocation is invalid.
 */
static int median_x_gap(const Point* points, size_t count, double* median)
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
        (void)fprintf(stderr, "Input must have a finite, nonzero x range.\n");
        free(gaps);
        return 0;
    }
    qsort(gaps, ngaps, sizeof(*gaps), compare_doubles);
    *median = gaps[ngaps / 2];
    free(gaps);
    return 1;
}

/**
 * @brief Refines the period interval around the lowest-error candidate.
 * @param points Sorted observation points.
 * @param count Number of observations.
 * @param left Left endpoint of the period interval.
 * @param right Right endpoint of the period interval.
 * @param best_period Best period found by the coarse scan.
 * @param best_error Mean squared error of the coarse best period.
 * @return The period with the lowest sampled or refined mean squared error.
 */
static double refine_period(const Point* points,
                            size_t count,
                            double left,
                            double right,
                            double best_period,
                            double best_error)
{
    double inner_left = right - (INVERSE_GOLDEN_RATIO * (right - left));
    double inner_right = left + (INVERSE_GOLDEN_RATIO * (right - left));
    double error_left = error_at(points, count, inner_left);
    double error_right = error_at(points, count, inner_right);
    for (int i = 0; i < GOLDEN_ITERATIONS; ++i)
    {
        if (error_left < error_right)
        {
            right = inner_right;
            inner_right = inner_left;
            error_right = error_left;
            inner_left = right - (INVERSE_GOLDEN_RATIO * (right - left));
            error_left = error_at(points, count, inner_left);
        }
        else
        {
            left = inner_left;
            inner_left = inner_right;
            error_left = error_right;
            inner_right = left + (INVERSE_GOLDEN_RATIO * (right - left));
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

/**
 * @brief Searches for and refines the period that minimizes the fit error.
 * @param points Sorted observation points.
 * @param count Number of observations.
 * @param result Destination for the selected period.
 * @return 1 on success, or 0 if the search range or fit is invalid.
 */
static int search_period(const Point* points, size_t count, double* result)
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
    double steps_needed = ceil((max_cycles - min_cycles) * SAMPLES_PER_CYCLE);
    if (!(min_period > 0) || !isfinite(max_period) || !(max_period > min_period) ||
        !isfinite(steps_needed) || steps_needed > MAX_STEPS)
    {
        (void)fprintf(stderr, "Cannot search the automatic period range for these x values.\n");
        return 0;
    }

    int steps = (int)fmax(1, steps_needed);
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

    double left = span / (min_cycles + (fmin(steps, best_index + 1) * cycle_step));
    double right = span / (min_cycles + (fmax(0, best_index - 1) * cycle_step));
    *result = refine_period(points, count, left, right, best_period, best_error);
    return 1;
}

/**
 * @brief Prints command-line usage to standard error.
 * @param program Program name to include in the usage message.
 */
static void print_usage(const char* program)
{
    (void)fprintf(stderr, "Usage: %s [-p period] < data.txt\n", program);
}

/**
 * @brief Parses the optional fixed period argument.
 * @param argc Argument count.
 * @param argv Argument vector.
 * @param period Destination for a fixed positive period, or 0 for automatic fitting.
 * @return 1 on success, or 0 for invalid arguments.
 *
 * A period of 0 requests automatic period fitting.
 */
static int parse_period(int argc, char** argv, double* period)
{
    *period = 0.0;
    if (argc == 1)
    {
        return 1;
    }
    if (argc != 3 || strcmp(argv[1], "-p") != 0)
    {
        print_usage(argv[0]);
        return 0;
    }
    if (parse_double(argv[2], period) != 0 || !isfinite(*period) || *period <= 0.0)
    {
        (void)fprintf(stderr, "Period must be a positive finite number.\n");
        return 0;
    }
    return 1;
}

/**
 * @brief Reports fit parameters and prints residuals in original input order.
 * @param points Point array to restore to input order and evaluate.
 * @param count Number of points.
 * @param period Fitted or fixed period.
 * @param fit Fitted model coefficients.
 * @return 1 on success, or 0 if standard output cannot be written.
 */
static int report(Point* points, size_t count, double period, const Fit* fit)
{
    double origin = points[0].x;
    (void)fprintf(stderr, "model: offset + amplitude * cos(2*pi*(x - x_origin)/period + phase)\n");
    (void)fprintf(stderr, "x_origin  = %.12g\n", origin);
    (void)fprintf(stderr, "offset    = %.12g\n", fit->offset);
    (void)fprintf(stderr, "amplitude = %.12g\n", hypot(fit->cosine, fit->sine));
    (void)fprintf(stderr, "period    = %.12g\n", period);
    (void)fprintf(stderr, "phase     = %.12g radians\n", atan2(-fit->sine, fit->cosine));
    (void)fprintf(stderr, "rmse      = %.12g\n", sqrt(fit->mse));
    (void)fprintf(stderr, "iters     = %ld\n", iter);

    qsort(points, count, sizeof(*points), compare_input_order);
    for (size_t i = 0; i < count; ++i)
    {
        double fitted = fitted_value(fit, phase_angle(points[i].x, origin, period));
        (void)printf("%.17g %.17g\n", points[i].x, points[i].y - fitted);
    }
    if (fflush(stdout) == EOF)
    {
        (void)fprintf(stderr, "Failed to write fitted points.\n");
        return 0;
    }
    return 1;
}

/**
 * @brief Sorts points, finds or uses a period, and performs the final fit.
 * @param points Array of observations.
 * @param count Number of observations.
 * @param period Fixed positive period, or 0 to fit the period automatically.
 * @return 1 on success, or 0 if fitting or reporting fails.
 */
static int fit_and_report(Point* points, size_t count, double period)
{
    qsort(points, count, sizeof(*points), compare_points);
    if (period == 0.0 && !search_period(points, count, &period))
    {
        return 0;
    }
    Fit fit;
    if (!fit_period(points, count, period, &fit))
    {
        (void)fprintf(stderr, "Could not calculate the final fit.\n");
        return 0;
    }
    return report(points, count, period, &fit);
}

int main(int argc, char** argv)
{
    if (argc == 2 && strcmp(argv[1], "-h") == 0)
    {
        print_usage(argv[0]);
        (void)fprintf(stderr,
                      "  -p period  Fix the period in x units (default: fit it automatically).\n");
        (void)fprintf(stderr, "Input: x y pairs. Output: x and residual y values.\n");
        return EXIT_SUCCESS;
    }
    double period;
    if (!parse_period(argc, argv, &period))
    {
        return EXIT_FAILURE;
    }

    Point* points = NULL;
    size_t count = 0;
    int succeeded = read_points(&points, &count) && fit_and_report(points, count, period);
    free(points);
    return succeeded ? EXIT_SUCCESS : EXIT_FAILURE;
}
