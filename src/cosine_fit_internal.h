#ifndef COSINE_FIT_INTERNAL_H
#define COSINE_FIT_INTERNAL_H

#include "cosine_fit.h"

void cosine_fit_sort_by_x(CosineFitPoint* points, size_t count);
void cosine_fit_sort_by_input_order(CosineFitPoint* points, size_t count);
long cosine_fit_iteration_count(void);
void cosine_fit_reset_iteration_count(void);

#endif
