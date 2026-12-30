#ifndef COSINE_FIT_IO_H
#define COSINE_FIT_IO_H

#include "cosine_fit.h"

/**
 * @brief Reads finite x/y sample pairs from standard input.
 * @param points Receives the allocated sample array.
 * @param count Receives the number of samples.
 * @return Nonzero on success; zero for malformed input, fewer than four
 *         points, or allocation failure.
 */
int cosine_fit_read_points(CosineFitPoint** points, size_t* count);

#endif
