#include "cosine_fit.h"
#include "cosine_fit_internal.h"
#include "fit_io.h"
#include "parseutil.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COSINE_FIT_MIN_POINTS 4

/** @file
 * @brief Command-line interface for fitting cosine models to sample data.
 *
 * The executable reads finite x/y pairs, performs fixed or automatic period
 * fitting, writes model diagnostics to standard error, and writes residual
 * pairs to standard output in their original input order.
 */

/**
 * @brief Prints command-line syntax, model definition, and output descriptions.
 * @param program Executable name or path, typically argv[0].
 */
static void print_usage(const char* program)
{
    (void)fprintf(
        stderr,
        "Usage: %s [-p period] < data.txt\n"
        "Fit a cosine model to x y pairs from stdin and print residual x y pairs.\n"
        "Fitted function: y = offset + amplitude * cos(2*pi*(x - x_origin)/period + phase)\n"
        "stdout: x and residual y values in the original input order.\n"
        "stderr: fitted origin, offset, amplitude, period, phase, RMSE, and iteration count.\n"
        "By default the period is fitted automatically; use -p to fix it.\n",
        program);
}

/**
 * @brief Parses an optional fixed period from the command line.
 * @param argc Number of command-line arguments.
 * @param argv Command-line argument strings.
 * @param period Receives the positive fixed period, or zero for auto-fit.
 * @return Nonzero for valid arguments; zero otherwise.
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
    if (parse_double(argv[2], period) != 0 ||
        !isfinite(*period) || *period <= 0.0)
    {
        (void)fprintf(
            stderr, "Period must be a positive finite number.\n");
        return 0;
    }
    return 1;
}

/**
 * @brief Prints fitted parameters and residuals in input order.
 * @param points Fitted points, currently sorted by x.
 * @param count Number of points.
 * @param period Selected model period.
 * @param fit Fitted model coefficients and error.
 * @return Nonzero if output succeeds; zero if stdout cannot be flushed.
 */
static int report(CosineFitPoint* points,
                  size_t count,
                  double period,
                  const CosineFit* fit)
{
    double origin = points[0].x;
    (void)fprintf(
        stderr,
        "model: offset + amplitude * cos(2*pi*(x - x_origin)/period + phase)\n");
    (void)fprintf(stderr, "x_origin  = %.12g\n", origin);
    (void)fprintf(stderr, "offset    = %.12g\n", fit->offset);
    (void)fprintf(
        stderr, "amplitude = %.12g\n", hypot(fit->cosine, fit->sine));
    (void)fprintf(stderr, "period    = %.12g\n", period);
    (void)fprintf(
        stderr, "phase     = %.12g radians\n",
        atan2(-fit->sine, fit->cosine));
    (void)fprintf(stderr, "rmse      = %.12g\n", sqrt(fit->mse));
    (void)fprintf(
        stderr, "iters     = %ld\n", cosine_fit_iteration_count());

    cosine_fit_sort_by_input_order(points, count);
    for (size_t i = 0; i < count; ++i)
    {
        double fitted = cosine_fit_value(
            fit,
            cosine_fit_phase_angle(points[i].x, origin, period));
        (void)printf("%.17g %.17g\n", points[i].x,
                     points[i].y - fitted);
    }
    if (fflush(stdout) == EOF)
    {
        (void)fprintf(stderr, "Failed to write fitted points.\n");
        return 0;
    }
    return 1;
}

/**
 * @brief Orders observations, fits the model, then reports its results.
 * @param points Point array to sort and fit.
 * @param count Number of points.
 * @param period Fixed positive period, or zero to search automatically.
 * @return Nonzero on successful fitting and reporting.
 */
static int fit_and_report(CosineFitPoint* points,
                          size_t count,
                          double period)
{
    cosine_fit_sort_by_x(points, count);
    if (period <= 0.0 &&
        !cosine_fit_search_period(points, count, &period))
    {
        return 0;
    }
    CosineFit fit;
    if (!cosine_fit_fixed_period(points, count, period, &fit))
    {
        (void)fprintf(
            stderr, "Could not calculate the final fit.\n");
        return 0;
    }
    return report(points, count, period, &fit);
}

/**
 * @brief Parses options, reads samples, and runs the cosine fit.
 * @param argc Number of command-line arguments.
 * @param argv Command-line argument strings.
 * @return EXIT_SUCCESS on success or help display; EXIT_FAILURE on error.
 */
int main(int argc, char** argv)
{
    if (argc == 2 && strcmp(argv[1], "-h") == 0)
    {
        print_usage(argv[0]);
        return EXIT_SUCCESS;
    }
    double period;
    if (!parse_period(argc, argv, &period))
    {
        return EXIT_FAILURE;
    }

    cosine_fit_reset_iteration_count();
    CosineFitPoint* points = NULL;
    size_t count = 0;
    int succeeded =
        fit_read_points(&points, &count, COSINE_FIT_MIN_POINTS) &&
        fit_and_report(points, count, period);
    free(points);
    return succeeded ? EXIT_SUCCESS : EXIT_FAILURE;
}
