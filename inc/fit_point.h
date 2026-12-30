#ifndef FIT_POINT_H
#define FIT_POINT_H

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
} FitPoint;

#ifdef __cplusplus
}
#endif

#endif
