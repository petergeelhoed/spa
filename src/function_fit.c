#include "function_fit.h"
#include "cosine_fit.h"
#include "fit_io.h"
#include "parseutil.h"

#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INITIAL_VALUES_SIZE 2048
#define ERROR_SIZE 256
#define FUNCTION_OPTION_PREFIX "--func="
#define INITIAL_OPTION_PREFIX "--initial="
#define FUNCTION_OPTION_LENGTH (sizeof(FUNCTION_OPTION_PREFIX) - 1U)
#define INITIAL_OPTION_LENGTH (sizeof(INITIAL_OPTION_PREFIX) - 1U)

typedef struct
{
    const char* function_text;
    const char* initial_text;
} CommandLineOptions;

/** @file
 * @brief Command-line nonlinear least-squares fitting for user expressions.
 */

static void print_usage(const char* program)
{
    (void)fprintf(
        stderr,
        "Usage: %s --func='expression' [--initial=name=value,...] < data.txt\n"
        "Fit inferred parameters in a mathematical expression of x.\n"
        "Operators: + - * / ^; functions: sqrt, sin, cos, tan, exp, log, abs.\n"
        "Identifiers other than x, pi, e, and function names are fitted.\n"
        "Parameters start at 1 unless overridden with --initial.\n"
        "stdout: x and residual y values in input order.\n"
        "stderr: fitted parameters, RMSE, and iteration count.\n",
        program);
}

static int apply_initial_values(FunctionFitExpression* expression,
                                const char* initial_text,
                                char* error)
{
    if (strlen(initial_text) >= INITIAL_VALUES_SIZE)
    {
        (void)snprintf(error, ERROR_SIZE,
                       "--initial value list exceeds %d characters.",
                       INITIAL_VALUES_SIZE - 1);
        return 0;
    }
    char copy[INITIAL_VALUES_SIZE];
    (void)snprintf(copy, sizeof(copy), "%s", initial_text);
    char* token = copy;
    if (*token == '\0')
    {
        (void)snprintf(error, ERROR_SIZE,
                       "--initial requires name=value entries.");
        return 0;
    }
    for (;;)
    {
        char* next = strchr(token, ',');
        if (next)
        {
            *next = '\0';
        }
        char* separator = strchr(token, '=');
        if (!separator || separator == token || separator[1] == '\0')
        {
            (void)snprintf(error, ERROR_SIZE,
                           "Each --initial entry must have the form name=value.");
            return 0;
        }
        *separator = '\0';
        double value;
        if (parse_double(separator + 1, &value) != 0 || !isfinite(value))
        {
            (void)snprintf(error, ERROR_SIZE,
                           "Initial parameter values must be finite numbers.");
            return 0;
        }
        if (!function_fit_set_initial(expression, token, value, error,
                                      ERROR_SIZE))
        {
            return 0;
        }
        if (!next)
        {
            break;
        }
        token = next + 1;
        if (*token == '\0')
        {
            (void)snprintf(error, ERROR_SIZE,
                           "--initial entries must not be empty.");
            return 0;
        }
    }
    return 1;
}

static int parse_command_line(int argc,
                              char** argv,
                              CommandLineOptions* options)
{
    options->function_text = NULL;
    options->initial_text = NULL;
    for (int i = 1; i < argc; ++i)
    {
        if (strncmp(argv[i], FUNCTION_OPTION_PREFIX,
                    FUNCTION_OPTION_LENGTH) == 0 &&
            argv[i][FUNCTION_OPTION_LENGTH] != '\0')
        {
            if (options->function_text)
            {
                (void)fprintf(stderr, "--func may only be specified once.\n");
                return 0;
            }
            options->function_text = argv[i] + FUNCTION_OPTION_LENGTH;
        }
        else if (strncmp(argv[i], INITIAL_OPTION_PREFIX,
                         INITIAL_OPTION_LENGTH) == 0 &&
                 argv[i][INITIAL_OPTION_LENGTH] != '\0')
        {
            if (options->initial_text)
            {
                (void)fprintf(stderr, "--initial may only be specified once.\n");
                return 0;
            }
            options->initial_text = argv[i] + INITIAL_OPTION_LENGTH;
        }
        else
        {
            print_usage(argv[0]);
            return 0;
        }
    }
    if (!options->function_text)
    {
        print_usage(argv[0]);
        return 0;
    }
    return 1;
}

static int fit_and_report(FunctionFitExpression* expression,
                          const char* function_text,
                          char* error)
{
    CosineFitPoint* points = NULL;
    size_t count = 0;
    if (!fit_read_points(&points, &count,
                         function_fit_parameter_count(expression) + 1))
    {
        free(points);
        return 0;
    }

    double mse;
    size_t iterations;
    if (!function_fit_run(expression, points, count, &mse, &iterations,
                          error, ERROR_SIZE))
    {
        (void)fprintf(stderr, "Could not fit function: %s\n", error);
        free(points);
        return 0;
    }

    (void)fprintf(stderr, "function: %s\n", function_text);
    for (size_t i = 0; i < function_fit_parameter_count(expression); ++i)
    {
        (void)fprintf(stderr, "%s = %.12g\n",
                      function_fit_parameter_name(expression, i),
                      function_fit_parameter_value(expression, i));
    }
    (void)fprintf(stderr, "rmse = %.12g\n", sqrt(mse));
    (void)fprintf(stderr, "iters = %zu\n", iterations);

    int succeeded = 1;
    for (size_t i = 0; i < count; ++i)
    {
        double fitted;
        if (!function_fit_evaluate(expression, points[i].x, &fitted))
        {
            (void)fprintf(stderr, "Failed to evaluate fitted function.\n");
            succeeded = 0;
            break;
        }
        (void)printf("%.17g %.17g\n", points[i].x, points[i].y - fitted);
    }
    if (succeeded && fflush(stdout) == EOF)
    {
        (void)fprintf(stderr, "Failed to write fitted points.\n");
        succeeded = 0;
    }

    free(points);
    return succeeded;
}

/**
 * @brief Parses an expression and fits its inferred parameters to input data.
 * @param argc Number of command-line arguments.
 * @param argv Command-line argument strings.
 * @return EXIT_SUCCESS on a completed fit or help display; EXIT_FAILURE for
 *         invalid arguments, input, or a fit that cannot converge.
 */
int main(int argc, char** argv)
{
    (void)setlocale(LC_NUMERIC, "C");

    if (argc == 2 && (strcmp(argv[1], "-h") == 0 ||
                      strcmp(argv[1], "--help") == 0))
    {
        print_usage(argv[0]);
        return EXIT_SUCCESS;
    }

    CommandLineOptions options;
    if (!parse_command_line(argc, argv, &options))
    {
        return EXIT_FAILURE;
    }

    char error[ERROR_SIZE] = {0};
    FunctionFitExpression* expression =
        function_fit_parse(options.function_text, error, sizeof(error));
    if (!expression)
    {
        (void)fprintf(stderr, "Invalid function: %s\n", error);
        return EXIT_FAILURE;
    }
    if (options.initial_text &&
        !apply_initial_values(expression, options.initial_text, error))
    {
        (void)fprintf(stderr, "Invalid initial values: %s\n", error);
        function_fit_free(expression);
        return EXIT_FAILURE;
    }

    int succeeded =
        fit_and_report(expression, options.function_text, error);
    function_fit_free(expression);
    return succeeded ? EXIT_SUCCESS : EXIT_FAILURE;
}
