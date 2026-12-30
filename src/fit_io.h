#ifndef FIT_IO_H
#define FIT_IO_H

#include "cosine_fit.h"

/**
 * @brief Reads finite x/y sample pairs from standard input.
 * @param points Receives the allocated sample array.
 * @param count Receives the number of samples.
 * @param minimum_points Minimum required number of points.
 * @return Nonzero on success; zero for malformed input, too few points, or
 *         allocation failure.
 */
int fit_read_points(CosineFitPoint** points, size_t* count,
                    size_t minimum_points);

#endif
