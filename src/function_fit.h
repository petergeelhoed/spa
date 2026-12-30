#ifndef FUNCTION_FIT_H
#define FUNCTION_FIT_H

#include <stddef.h>

#include "cosine_fit.h"

typedef struct FunctionFitExpression FunctionFitExpression;

FunctionFitExpression* function_fit_parse(const char* text,
                                          char* error,
                                          size_t error_size);
void function_fit_free(FunctionFitExpression* expression);
size_t function_fit_parameter_count(const FunctionFitExpression* expression);
const char* function_fit_parameter_name(const FunctionFitExpression* expression,
                                        size_t index);
double function_fit_parameter_value(const FunctionFitExpression* expression,
                                    size_t index);
int function_fit_set_initial(FunctionFitExpression* expression,
                             const char* name,
                             double value,
                             char* error,
                             size_t error_size);
int function_fit_run(FunctionFitExpression* expression,
                     const CosineFitPoint* points,
                     size_t count,
                     double* mse,
                     size_t* iterations,
                     char* error,
                     size_t error_size);
int function_fit_evaluate(const FunctionFitExpression* expression,
                          double independent_variable,
                          double* result);

#endif
