#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846
#define MAX_STEPS 100000

typedef struct
{
    double x, y;
    size_t input_order;
} Point;

typedef struct
{
    double offset, cosine, sine, mse;
} Fit;

static int compare_points(const void* a, const void* b)
{
    const Point* p = a;
    const Point* q = b;
    return (p->x > q->x) - (p->x < q->x);
}

static int compare_doubles(const void* a, const void* b)
{
    double p = *(const double*)a;
    double q = *(const double*)b;
    return (p > q) - (p < q);
}

static int compare_input_order(const void* a, const void* b)
{
    const Point* p = a;
    const Point* q = b;
    return (p->input_order > q->input_order) - (p->input_order < q->input_order);
}

/* Solve the linear least-squares problem for one fixed period. */
static int fit_period(const Point* points, size_t n, double period, Fit* fit)
{
    double m[3][4] = {{0}};
    double origin = points[0].x;
    for (size_t i = 0; i < n; ++i)
    {
        double angle = 2.0 * PI * ((points[i].x - origin) / period);
        double v[3] = {1.0, cos(angle), sin(angle)};
        for (int j = 0; j < 3; ++j)
        {
            for (int k = 0; k < 3; ++k)
            {
                m[j][k] += v[j] * v[k] / n;
            }
            m[j][3] += v[j] * points[i].y / n;
        }
    }

    for (int col = 0; col < 3; ++col)
    {
        int pivot = col;
        for (int row = col + 1; row < 3; ++row)
        {
            if (fabs(m[row][col]) > fabs(m[pivot][col]))
            {
                pivot = row;
            }
        }
        if (!isfinite(m[pivot][col]) || fabs(m[pivot][col]) < 1e-12)
        {
            return 0;
        }
        for (int k = col; k < 4; ++k)
        {
            double tmp = m[col][k];
            m[col][k] = m[pivot][k];
            m[pivot][k] = tmp;
        }
        double divisor = m[col][col];
        for (int k = col; k < 4; ++k)
        {
            m[col][k] /= divisor;
        }
        for (int row = 0; row < 3; ++row)
        {
            if (row == col)
            {
                continue;
            }
            double factor = m[row][col];
            for (int k = col; k < 4; ++k)
            {
                m[row][k] -= factor * m[col][k];
            }
        }
    }

    fit->offset = m[0][3];
    fit->cosine = m[1][3];
    fit->sine = m[2][3];
    fit->mse = 0;
    for (size_t i = 0; i < n; ++i)
    {
        double angle = 2.0 * PI * ((points[i].x - origin) / period);
        double residual =
            points[i].y - fit->offset - (fit->cosine * cos(angle)) - (fit->sine * sin(angle));
        fit->mse += residual * residual / n;
    }
    return isfinite(fit->mse) && isfinite(fit->offset) && isfinite(fit->cosine) &&
           isfinite(fit->sine);
}

static double error_at(const Point* points, size_t n, double period)
{
    Fit fit;
    return fit_period(points, n, period, &fit) ? fit.mse : INFINITY;
}

int main(int argc, char** argv)
{
    double best_period = 0.0;
    if (argc == 2 && strcmp(argv[1], "-h") == 0)
    {
        fprintf(stderr, "Usage: %s [-p period] < data.txt\n", argv[0]);
        fprintf(stderr,
                "  -p period  Fix the period in x units (default: fit it automatically).\n");
        fprintf(stderr, "Input: x y pairs. Output: x and residual y values.\n");
        return 0;
    }
    if (argc != 1)
    {
        if (argc != 3 || strcmp(argv[1], "-p") != 0)
        {
            fprintf(stderr, "Usage: %s [-p period] < data.txt\n", argv[0]);
            return 1;
        }
        char* end;
        errno = 0;
        best_period = strtod(argv[2], &end);
        if (end == argv[2] || *end != '\0' || errno == ERANGE || !isfinite(best_period) ||
            best_period <= 0.0)
        {
            fprintf(stderr, "Period must be a positive finite number.\n");
            return 1;
        }
    }
    Point* points = NULL;
    size_t n = 0;
    size_t capacity = 0;
    Point p;
    int read_count;
    while ((read_count = scanf("%lf %lf", &p.x, &p.y)) == 2)
    {
        if (!isfinite(p.x) || !isfinite(p.y))
        {
            fprintf(stderr, "Input values must be finite.\n");
            free(points);
            return 1;
        }
        if (n == capacity)
        {
            size_t next = capacity ? capacity * 2 : 128;
            if (next < capacity || next > (size_t)-1 / sizeof(*points))
            {
                fprintf(stderr, "Too many input points.\n");
                free(points);
                return 1;
            }
            Point* tmp = realloc(points, next * sizeof(*points));
            if (!tmp)
            {
                fprintf(stderr, "Out of memory.\n");
                free(points);
                return 1;
            }
            points = tmp;
            capacity = next;
        }
        p.input_order = n;
        points[n++] = p;
    }
    if (read_count != EOF || ferror(stdin))
    {
        fprintf(stderr, "Expected pairs of numbers on stdin.\n");
        free(points);
        return 1;
    }
    if (n < 4)
    {
        fprintf(stderr, "At least four points are required.\n");
        free(points);
        return 1;
    }
    qsort(points, n, sizeof(*points), compare_points);
    if (best_period == 0.0)
    {
        double span = points[n - 1].x - points[0].x;
        double* gaps = malloc((n - 1) * sizeof(*gaps));
        if (!gaps)
        {
            fprintf(stderr, "Out of memory.\n");
            free(points);
            return 1;
        }
        size_t ngaps = 0;
        for (size_t i = 1; i < n; ++i)
        {
            double gap = points[i].x - points[i - 1].x;
            if (gap > 0)
            {
                gaps[ngaps++] = gap;
            }
        }
        if (!ngaps || !isfinite(span))
        {
            fprintf(stderr, "Input must have a finite, nonzero x range.\n");
            free(gaps);
            free(points);
            return 1;
        }
        qsort(gaps, ngaps, sizeof(*gaps), compare_doubles);
        double median_gap = gaps[ngaps / 2];
        free(gaps);

        double min_period = 2.0 * median_gap;
        double max_period = 10.0 * span;
        double min_cycles = span / max_period;
        double max_cycles = span / min_period;
        double steps_needed = ceil((max_cycles - min_cycles) * 8.0);
        if (!(min_period > 0) || !isfinite(max_period) || !(max_period > min_period) ||
            !isfinite(steps_needed) || steps_needed > MAX_STEPS)
        {
            fprintf(stderr, "Cannot search the automatic period range for these x values.\n");
            free(points);
            return 1;
        }
        int steps = (int)fmax(1, steps_needed);
        double cycle_step = (max_cycles - min_cycles) / steps;
        best_period = max_period;
        double best_error = INFINITY;
        int best_index = 0;
        for (int i = 0; i <= steps; ++i)
        {
            double period = span / (min_cycles + i * cycle_step);
            double error = error_at(points, n, period);
            if (error < best_error)
            {
                best_error = error;
                best_period = period;
                best_index = i;
            }
        }
        if (!isfinite(best_error))
        {
            fprintf(stderr, "Could not fit a cosine to the input.\n");
            free(points);
            return 1;
        }

        double left = span / (min_cycles + fmin(steps, best_index + 1) * cycle_step);
        double right = span / (min_cycles + fmax(0, best_index - 1) * cycle_step);
        const double ratio = 0.6180339887498949;
        double a = right - (ratio * (right - left));
        double b = left + (ratio * (right - left));
        double ea = error_at(points, n, a);
        double eb = error_at(points, n, b);
        for (int i = 0; i < 80; ++i)
        {
            if (ea < eb)
            {
                right = b;
                b = a;
                eb = ea;
                a = right - ratio * (right - left);
                ea = error_at(points, n, a);
            }
            else
            {
                left = a;
                a = b;
                ea = eb;
                b = left + ratio * (right - left);
                eb = error_at(points, n, b);
            }
        }
        if (ea < best_error)
        {
            best_error = ea;
            best_period = a;
        }
        if (eb < best_error)
        {
            best_period = b;
        }
    }
    Fit fit;
    if (!fit_period(points, n, best_period, &fit))
    {
        fprintf(stderr, "Could not calculate the final fit.\n");
        free(points);
        return 1;
    }
    double origin = points[0].x;
    fprintf(stderr, "model: offset + amplitude * cos(2*pi*(x - x_origin)/period + phase)\n");
    fprintf(stderr, "x_origin  = %.12g\n", origin);
    fprintf(stderr, "offset    = %.12g\n", fit.offset);
    fprintf(stderr, "amplitude = %.12g\n", hypot(fit.cosine, fit.sine));
    fprintf(stderr, "period    = %.12g\n", best_period);
    fprintf(stderr, "phase     = %.12g radians\n", atan2(-fit.sine, fit.cosine));
    fprintf(stderr, "rmse      = %.12g\n", sqrt(fit.mse));
    qsort(points, n, sizeof(*points), compare_input_order);
    for (size_t i = 0; i < n; ++i)
    {
        double angle = 2.0 * PI * ((points[i].x - origin) / best_period);
        double fitted = fit.offset + (fit.cosine * cos(angle)) + (fit.sine * sin(angle));
        printf("%.17g %.17g\n", points[i].x, points[i].y - fitted);
    }
    free(points);
    if (fflush(stdout) == EOF)
    {
        fprintf(stderr, "Failed to write fitted points.\n");
        return 1;
    }
    return 0;
}
