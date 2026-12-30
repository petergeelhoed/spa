#include "cosine_fit.h"
#include "fit_io.h"
#include "parseutil.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COSINE_FIT_INITIAL_CAPACITY 128
#define COSINE_FIT_TOKEN_SIZE 256

/** @file
 * @brief Private stdin parsing and dynamic storage for fitting samples.
 */

/**
 * @brief Reads and parses one whitespace-delimited floating-point token.
 * @param value Receives the parsed value.
 * @return 1 for a number, 0 at clean end of input, or -1 for invalid input.
 */
static int read_number(double* value)
{
    char token[COSINE_FIT_TOKEN_SIZE];
    if (scanf("%255s", token) != 1)
    {
        return ferror(stdin) ? -1 : 0;
    }
    if (strlen(token) == COSINE_FIT_TOKEN_SIZE - 1 ||
        parse_double(token, value) != 0)
    {
        return -1;
    }
    return 1;
}

/**
 * @brief Appends a point, growing the allocated array when needed.
 * @param points Address of the point array pointer.
 * @param count Address of the current number of points.
 * @param capacity Address of the allocated element capacity.
 * @param point Sample to append; its input position is assigned here.
 * @return Nonzero on success; zero if capacity overflows or allocation fails.
 */
static int append_point(CosineFitPoint** points,
                        size_t* count,
                        size_t* capacity,
                        CosineFitPoint point)
{
    if (*count == *capacity)
    {
        size_t next = *capacity ? *capacity * 2
                                : COSINE_FIT_INITIAL_CAPACITY;
        if (next < *capacity ||
            next > (size_t)-1 / sizeof(**points))
        {
            (void)fprintf(stderr, "Too many input points.\n");
            return 0;
        }
        CosineFitPoint* tmp =
            realloc(*points, next * sizeof(**points));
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

int fit_read_points(CosineFitPoint** points,
                    size_t* count,
                    size_t minimum_points)
{
    size_t capacity = 0;
    CosineFitPoint point = {0};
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
    if (*count < minimum_points)
    {
        (void)fprintf(stderr, "At least %zu points are required.\n",
                      minimum_points);
        return 0;
    }
    return 1;
}
