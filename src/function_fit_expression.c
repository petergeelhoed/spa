#include "function_fit.h"
#include "cosine_fit.h"

#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_EXPRESSION_LENGTH 2048
#define MAX_EXPRESSION_NODES 512
#define MAX_EXPRESSION_PARAMETERS 32
#define MAX_EXPRESSION_DEPTH 64
#define MAX_FIT_ITERATIONS 200

typedef enum
{
    NODE_NUMBER,
    NODE_X,
    NODE_PARAMETER,
    NODE_ADD,
    NODE_SUBTRACT,
    NODE_MULTIPLY,
    NODE_DIVIDE,
    NODE_POWER,
    NODE_NEGATE,
    NODE_SQRT,
    NODE_SIN,
    NODE_COS,
    NODE_TAN,
    NODE_EXP,
    NODE_LOG,
    NODE_ABS
} NodeType;

typedef struct
{
    NodeType type;
    int left;
    int right;
    size_t parameter;
    double number;
} ExpressionNode;

typedef struct
{
    char name[64];
    double value;
    int has_initial;
} FitParameter;

struct FunctionFitExpression
{
    ExpressionNode nodes[MAX_EXPRESSION_NODES];
    size_t node_count;
    FitParameter parameters[MAX_EXPRESSION_PARAMETERS];
    size_t parameter_count;
    int root;
};

typedef struct
{
    const char* cursor;
    unsigned int depth;
    FunctionFitExpression* expression;
    char* error;
    size_t error_size;
} Parser;

static void set_error(char* error, size_t error_size, const char* message)
{
    if (error && error_size)
    {
        size_t length = strlen(message);
        if (length >= error_size)
            length = error_size - 1;
        (void)memcpy(error, message, length);
        error[length] = '\0';
    }
}

static void skip_space(Parser* parser)
{
    while (isspace((unsigned char)*parser->cursor))
    {
        parser->cursor++;
    }
}

static int add_node(Parser* parser, ExpressionNode node)
{
    if (parser->expression->node_count == MAX_EXPRESSION_NODES)
    {
        set_error(parser->error, parser->error_size,
                  "Function expression is too complex.");
        return -1;
    }
    int index = (int)parser->expression->node_count;
    parser->expression->nodes[parser->expression->node_count++] = node;
    return index;
}

static int make_node(Parser* parser, NodeType type, int left, int right)
{
    ExpressionNode node = {type, left, right, 0, 0.0};
    return add_node(parser, node);
}

static int get_parameter(Parser* parser, const char* name, size_t length)
{
    for (size_t i = 0; i < parser->expression->parameter_count; ++i)
    {
        if (strlen(parser->expression->parameters[i].name) == length &&
            strncmp(parser->expression->parameters[i].name, name, length) == 0)
        {
            return (int)i;
        }
    }
    if (parser->expression->parameter_count == MAX_EXPRESSION_PARAMETERS)
    {
        set_error(parser->error, parser->error_size,
                  "Function uses more than 32 fitted parameters.");
        return -1;
    }
    size_t index = parser->expression->parameter_count++;
    FitParameter* parameter = &parser->expression->parameters[index];
    (void)memcpy(parameter->name, name, length);
    parameter->name[length] = '\0';
    parameter->value = 1.0;
    parameter->has_initial = 0;
    return (int)index;
}

static NodeType function_type(const char* name, size_t length)
{
    if (length == 4 && strncmp(name, "sqrt", length) == 0)
        return NODE_SQRT;
    if (length == 3 && strncmp(name, "sin", length) == 0)
        return NODE_SIN;
    if (length == 3 && strncmp(name, "cos", length) == 0)
        return NODE_COS;
    if (length == 3 && strncmp(name, "tan", length) == 0)
        return NODE_TAN;
    if (length == 3 && strncmp(name, "exp", length) == 0)
        return NODE_EXP;
    if (length == 3 && strncmp(name, "log", length) == 0)
        return NODE_LOG;
    if (length == 3 && strncmp(name, "abs", length) == 0)
        return NODE_ABS;
    return NODE_NUMBER;
}

static int parse_expression(Parser* parser);
static int parse_unary(Parser* parser);

static int parse_primary(Parser* parser)
{
    skip_space(parser);
    if (*parser->cursor == '(')
    {
        if (parser->depth == MAX_EXPRESSION_DEPTH)
        {
            set_error(parser->error, parser->error_size,
                      "Function expression is nested too deeply.");
            return -1;
        }
        parser->cursor++;
        parser->depth++;
        int result = parse_expression(parser);
        parser->depth--;
        skip_space(parser);
        if (*parser->cursor != ')')
        {
            set_error(parser->error, parser->error_size,
                      "Expected ')' in function expression.");
            return -1;
        }
        parser->cursor++;
        return result;
    }

    if (isdigit((unsigned char)*parser->cursor) || *parser->cursor == '.')
    {
        errno = 0;
        char* end = NULL;
        double value = strtod(parser->cursor, &end);
        if (end == parser->cursor || errno == ERANGE || !isfinite(value))
        {
            set_error(parser->error, parser->error_size,
                      "Invalid numeric value in function expression.");
            return -1;
        }
        parser->cursor = end;
        ExpressionNode node = {NODE_NUMBER, -1, -1, 0, value};
        return add_node(parser, node);
    }

    if (isalpha((unsigned char)*parser->cursor) || *parser->cursor == '_')
    {
        char name[64];
        size_t length = 0;
        while (isalnum((unsigned char)*parser->cursor) ||
               *parser->cursor == '_')
        {
            if (length == sizeof(name) - 1)
            {
                set_error(parser->error, parser->error_size,
                          "Identifiers must be at most 63 characters.");
                return -1;
            }
            name[length++] = *parser->cursor++;
        }
        name[length] = '\0';
        skip_space(parser);

        if (*parser->cursor == '(')
        {
            NodeType type = function_type(name, length);
            if (type == NODE_NUMBER)
            {
                set_error(parser->error, parser->error_size,
                          "Unsupported function in expression.");
                return -1;
            }
            if (parser->depth == MAX_EXPRESSION_DEPTH)
            {
                set_error(parser->error, parser->error_size,
                          "Function expression is nested too deeply.");
                return -1;
            }
            parser->cursor++;
            parser->depth++;
            int argument = parse_expression(parser);
            parser->depth--;
            skip_space(parser);
            if (*parser->cursor != ')')
            {
                set_error(parser->error, parser->error_size,
                          "Expected ')' after function argument.");
                return -1;
            }
            parser->cursor++;
            return make_node(parser, type, argument, -1);
        }

        if (strcmp(name, "x") == 0)
        {
            ExpressionNode node = {NODE_X, -1, -1, 0, 0.0};
            return add_node(parser, node);
        }
        if (strcmp(name, "pi") == 0 || strcmp(name, "e") == 0)
        {
            double value = strcmp(name, "pi") == 0
                               ? 3.14159265358979323846
                               : 2.71828182845904523536;
            ExpressionNode node = {NODE_NUMBER, -1, -1, 0, value};
            return add_node(parser, node);
        }
        if (function_type(name, length) != NODE_NUMBER)
        {
            set_error(parser->error, parser->error_size,
                      "Function names must be followed by parentheses.");
            return -1;
        }
        int parameter = get_parameter(parser, name, length);
        if (parameter < 0)
        {
            return -1;
        }
        ExpressionNode node = {NODE_PARAMETER, -1, -1,
                               (size_t)parameter, 0.0};
        return add_node(parser, node);
    }

    set_error(parser->error, parser->error_size,
              "Expected a number, identifier, or parenthesized expression.");
    return -1;
}

static int parse_power(Parser* parser)
{
    int left = parse_primary(parser);
    if (left < 0)
    {
        return -1;
    }
    skip_space(parser);
    if (*parser->cursor == '^')
    {
        parser->cursor++;
        int right = parse_unary(parser);
        if (right < 0)
        {
            return -1;
        }
        return make_node(parser, NODE_POWER, left, right);
    }
    return left;
}

static int parse_unary(Parser* parser)
{
    skip_space(parser);
    if (*parser->cursor == '+')
    {
        parser->cursor++;
        return parse_unary(parser);
    }
    if (*parser->cursor == '-')
    {
        parser->cursor++;
        int operand = parse_unary(parser);
        return operand < 0 ? -1 : make_node(parser, NODE_NEGATE, operand, -1);
    }
    return parse_power(parser);
}

static int parse_term(Parser* parser)
{
    int left = parse_unary(parser);
    if (left < 0)
    {
        return -1;
    }
    for (;;)
    {
        skip_space(parser);
        NodeType type;
        if (*parser->cursor == '*')
            type = NODE_MULTIPLY;
        else if (*parser->cursor == '/')
            type = NODE_DIVIDE;
        else
            return left;
        parser->cursor++;
        int right = parse_unary(parser);
        if (right < 0)
        {
            return -1;
        }
        left = make_node(parser, type, left, right);
        if (left < 0)
        {
            return -1;
        }
    }
}

static int parse_expression(Parser* parser)
{
    int left = parse_term(parser);
    if (left < 0)
    {
        return -1;
    }
    for (;;)
    {
        skip_space(parser);
        NodeType type;
        if (*parser->cursor == '+')
            type = NODE_ADD;
        else if (*parser->cursor == '-')
            type = NODE_SUBTRACT;
        else
            return left;
        parser->cursor++;
        int right = parse_term(parser);
        if (right < 0)
        {
            return -1;
        }
        left = make_node(parser, type, left, right);
        if (left < 0)
        {
            return -1;
        }
    }
}

FunctionFitExpression* function_fit_parse(const char* text,
                                          char* error,
                                          size_t error_size)
{
    if (error && error_size)
        error[0] = '\0';
    if (!text || !*text || strlen(text) > MAX_EXPRESSION_LENGTH)
    {
        set_error(error, error_size,
                  "Function expression is empty or too long (maximum 2048 characters).");
        return NULL;
    }
    FunctionFitExpression* expression = calloc(1, sizeof(*expression));
    if (!expression)
    {
        set_error(error, error_size, "Out of memory parsing function.");
        return NULL;
    }
    Parser parser = {text, 0, expression, error, error_size};
    expression->root = parse_expression(&parser);
    skip_space(&parser);
    if (expression->root < 0 || *parser.cursor != '\0')
    {
        if (error && error_size && error[0] == '\0')
        {
            set_error(error, error_size,
                      "Unexpected characters at the end of the function expression.");
        }
        free(expression);
        return NULL;
    }
    if (expression->parameter_count == 0)
    {
        set_error(error, error_size,
                  "Function expression must contain at least one fitted parameter.");
        free(expression);
        return NULL;
    }
    return expression;
}

void function_fit_free(FunctionFitExpression* expression)
{
    free(expression);
}

size_t function_fit_parameter_count(const FunctionFitExpression* expression)
{
    return expression->parameter_count;
}

const char* function_fit_parameter_name(const FunctionFitExpression* expression,
                                        size_t index)
{
    return expression->parameters[index].name;
}

double function_fit_parameter_value(const FunctionFitExpression* expression,
                                    size_t index)
{
    return expression->parameters[index].value;
}

int function_fit_set_initial(FunctionFitExpression* expression,
                             const char* name,
                             double value,
                             char* error,
                             size_t error_size)
{
    for (size_t i = 0; i < expression->parameter_count; ++i)
    {
        FitParameter* parameter = &expression->parameters[i];
        if (strcmp(parameter->name, name) == 0)
        {
            if (parameter->has_initial)
            {
                set_error(error, error_size,
                          "An initial value was specified more than once.");
                return 0;
            }
            parameter->value = value;
            parameter->has_initial = 1;
            return 1;
        }
    }
    set_error(error, error_size,
              "Initial value refers to a name that is not a fitted parameter.");
    return 0;
}

static int evaluate_node(const FunctionFitExpression* expression,
                         int index,
                         double x,
                         const double* parameters,
                         double* result)
{
    const ExpressionNode* node = &expression->nodes[index];
    if (node->type == NODE_NUMBER)
        *result = node->number;
    else if (node->type == NODE_X)
        *result = x;
    else if (node->type == NODE_PARAMETER)
        *result = parameters[node->parameter];
    else
    {
        double left;
        if (!evaluate_node(expression, node->left, x, parameters, &left))
            return 0;
        if (node->type == NODE_NEGATE)
            *result = -left;
        else if (node->type == NODE_SQRT)
        {
            if (left < 0.0)
                return 0;
            *result = sqrt(left);
        }
        else if (node->type == NODE_SIN)
            *result = sin(left);
        else if (node->type == NODE_COS)
            *result = cos(left);
        else if (node->type == NODE_TAN)
            *result = tan(left);
        else if (node->type == NODE_EXP)
            *result = exp(left);
        else if (node->type == NODE_LOG)
        {
            if (left <= 0.0)
                return 0;
            *result = log(left);
        }
        else if (node->type == NODE_ABS)
            *result = fabs(left);
        else
        {
            double right;
            if (!evaluate_node(expression, node->right, x, parameters, &right))
                return 0;
            switch (node->type)
            {
            case NODE_ADD:
                *result = left + right;
                break;
            case NODE_SUBTRACT:
                *result = left - right;
                break;
            case NODE_MULTIPLY:
                *result = left * right;
                break;
            case NODE_DIVIDE:
                if (fpclassify(right) == FP_ZERO)
                    return 0;
                *result = left / right;
                break;
            case NODE_POWER:
                *result = pow(left, right);
                break;
            case NODE_NUMBER:
            case NODE_X:
            case NODE_PARAMETER:
            case NODE_NEGATE:
            case NODE_SQRT:
            case NODE_SIN:
            case NODE_COS:
            case NODE_TAN:
            case NODE_EXP:
            case NODE_LOG:
            case NODE_ABS:
                return 0;
            default:
                return 0;
            }
        }
    }
    return isfinite(*result);
}

int function_fit_evaluate(const FunctionFitExpression* expression,
                          double x,
                          double* result)
{
    double parameters[MAX_EXPRESSION_PARAMETERS];
    for (size_t i = 0; i < expression->parameter_count; ++i)
        parameters[i] = expression->parameters[i].value;
    return evaluate_node(expression, expression->root, x, parameters, result);
}

static int evaluate_points(const FunctionFitExpression* expression,
                           const CosineFitPoint* points,
                           size_t count,
                           const double* parameters,
                           double* values,
                           double* sum_squared_error)
{
    double sum = 0.0;
    for (size_t i = 0; i < count; ++i)
    {
        if (!evaluate_node(expression, expression->root, points[i].x,
                           parameters, &values[i]))
            return 0;
        double residual = points[i].y - values[i];
        sum += residual * residual;
        if (!isfinite(sum))
            return 0;
    }
    if (sum_squared_error)
        *sum_squared_error = sum;
    return 1;
}

static int solve_system(double matrix[MAX_EXPRESSION_PARAMETERS]
                                     [MAX_EXPRESSION_PARAMETERS + 1],
                        size_t size,
                        double* solution)
{
    for (size_t col = 0; col < size; ++col)
    {
        size_t pivot = col;
        for (size_t row = col + 1; row < size; ++row)
        {
            if (fabs(matrix[row][col]) > fabs(matrix[pivot][col]))
                pivot = row;
        }
        if (!isfinite(matrix[pivot][col]) ||
            fpclassify(matrix[pivot][col]) == FP_ZERO)
            return 0;
        for (size_t j = col; j <= size; ++j)
        {
            double tmp = matrix[col][j];
            matrix[col][j] = matrix[pivot][j];
            matrix[pivot][j] = tmp;
        }
        for (size_t row = col + 1; row < size; ++row)
        {
            double factor = matrix[row][col] / matrix[col][col];
            for (size_t j = col; j <= size; ++j)
                matrix[row][j] -= factor * matrix[col][j];
        }
    }
    for (size_t reverse = size; reverse > 0; --reverse)
    {
        size_t row = reverse - 1;
        double value = matrix[row][size];
        for (size_t col = row + 1; col < size; ++col)
            value -= matrix[row][col] * solution[col];
        solution[row] = value / matrix[row][row];
        if (!isfinite(solution[row]))
            return 0;
    }
    return 1;
}

int function_fit_run(FunctionFitExpression* expression,
                     const CosineFitPoint* points,
                     size_t count,
                     double* mse,
                     size_t* iterations,
                     char* error,
                     size_t error_size)
{
    const size_t parameter_count = expression->parameter_count;
    if (count <= parameter_count)
    {
        set_error(error, error_size,
                  "Provide more data points than fitted parameters.");
        return 0;
    }
    if (count > (size_t)-1 / parameter_count ||
        count * parameter_count > (size_t)-1 / sizeof(double))
    {
        set_error(error, error_size, "Input is too large to fit.");
        return 0;
    }

    double* values = malloc(count * sizeof(*values));
    double* trial_values = malloc(count * sizeof(*trial_values));
    double* positive_values = malloc(count * sizeof(*positive_values));
    double* negative_values = malloc(count * sizeof(*negative_values));
    double* jacobian = malloc(count * parameter_count * sizeof(*jacobian));
    double* trial_parameters = malloc(parameter_count * sizeof(*trial_parameters));
    if (!values || !trial_values || !positive_values || !negative_values ||
        !jacobian || !trial_parameters)
    {
        free(values);
        free(trial_values);
        free(positive_values);
        free(negative_values);
        free(jacobian);
        free(trial_parameters);
        set_error(error, error_size, "Out of memory fitting function.");
        return 0;
    }

    double parameters[MAX_EXPRESSION_PARAMETERS];
    for (size_t j = 0; j < parameter_count; ++j)
        parameters[j] = expression->parameters[j].value;
    double sum_squared_error;
    if (!evaluate_points(expression, points, count, parameters, values,
                         &sum_squared_error))
    {
        set_error(error, error_size,
                  "Initial parameter values produce an invalid function value.");
        goto failure;
    }

    double lambda = 1e-3;
    int converged = 0;
    *iterations = 0;
    for (size_t iteration = 0; iteration < MAX_FIT_ITERATIONS; ++iteration)
    {
        *iterations = iteration + 1;
        double normal[MAX_EXPRESSION_PARAMETERS]
                     [MAX_EXPRESSION_PARAMETERS + 1] = {{0}};
        double gradient[MAX_EXPRESSION_PARAMETERS] = {0};

        for (size_t j = 0; j < parameter_count; ++j)
        {
            double step = 1e-5 * (fabs(parameters[j]) + 1.0);
            double saved = parameters[j];
            parameters[j] = saved + step;
            int positive_valid =
                evaluate_points(expression, points, count, parameters,
                                positive_values, NULL);
            parameters[j] = saved - step;
            int negative_valid =
                evaluate_points(expression, points, count, parameters,
                                negative_values, NULL);
            parameters[j] = saved;
            if (!positive_valid && !negative_valid)
            {
                set_error(error, error_size,
                          "Could not calculate a parameter derivative; check the function domain or initial values.");
                goto failure;
            }
            for (size_t i = 0; i < count; ++i)
            {
                double derivative;
                if (positive_valid && negative_valid)
                    derivative =
                        (positive_values[i] - negative_values[i]) / (2.0 * step);
                else if (positive_valid)
                    derivative = (positive_values[i] - values[i]) / step;
                else
                    derivative = (values[i] - negative_values[i]) / step;
                jacobian[i * parameter_count + j] = derivative;
            }
        }

        for (size_t i = 0; i < count; ++i)
        {
            double residual = points[i].y - values[i];
            for (size_t j = 0; j < parameter_count; ++j)
            {
                double derivative_j = jacobian[i * parameter_count + j];
                gradient[j] += derivative_j * residual;
                for (size_t k = 0; k <= j; ++k)
                {
                    normal[j][k] +=
                        derivative_j * jacobian[i * parameter_count + k];
                }
            }
        }
        double max_gradient = 0.0;
        for (size_t j = 0; j < parameter_count; ++j)
        {
            if (fabs(gradient[j]) > max_gradient)
                max_gradient = fabs(gradient[j]);
            for (size_t k = 0; k < j; ++k)
                normal[k][j] = normal[j][k];
        }
        if (max_gradient <= 1e-10 * (1.0 + sum_squared_error))
        {
            converged = 1;
            break;
        }

        int accepted = 0;
        for (int attempt = 0; attempt < 24; ++attempt)
        {
            double system[MAX_EXPRESSION_PARAMETERS]
                         [MAX_EXPRESSION_PARAMETERS + 1] = {{0}};
            double delta[MAX_EXPRESSION_PARAMETERS] = {0};
            for (size_t j = 0; j < parameter_count; ++j)
            {
                for (size_t k = 0; k < parameter_count; ++k)
                    system[j][k] = normal[j][k];
                system[j][j] += lambda * (normal[j][j] + 1e-12);
                system[j][parameter_count] = gradient[j];
            }
            if (!solve_system(system, parameter_count, delta))
            {
                lambda *= 10.0;
                continue;
            }
            double max_delta = 0.0;
            double max_parameter = 0.0;
            for (size_t j = 0; j < parameter_count; ++j)
            {
                trial_parameters[j] = parameters[j] + delta[j];
                if (fabs(delta[j]) > max_delta)
                    max_delta = fabs(delta[j]);
                if (fabs(parameters[j]) > max_parameter)
                    max_parameter = fabs(parameters[j]);
            }
            double trial_error;
            if (evaluate_points(expression, points, count, trial_parameters,
                                trial_values, &trial_error) &&
                trial_error < sum_squared_error)
            {
                double improvement = sum_squared_error - trial_error;
                sum_squared_error = trial_error;
                memcpy(parameters, trial_parameters,
                       parameter_count * sizeof(*parameters));
                memcpy(values, trial_values, count * sizeof(*values));
                lambda = fmax(lambda / 3.0, 1e-12);
                accepted = 1;
                if (improvement <= 1e-12 * (1.0 + sum_squared_error) ||
                    max_delta <= 1e-8 * (1.0 + max_parameter))
                    converged = 1;
                break;
            }
            lambda *= 10.0;
        }
        if (converged)
            break;
        if (!accepted && lambda > 1e12)
        {
            set_error(error, error_size,
                      "Fit stalled; try different initial parameter values.");
            goto failure;
        }
    }
    if (!converged)
    {
        set_error(error, error_size,
                  "Fit did not converge within 200 iterations.");
        goto failure;
    }

    for (size_t j = 0; j < parameter_count; ++j)
        expression->parameters[j].value = parameters[j];
    *mse = sum_squared_error / (double)count;
    free(values);
    free(trial_values);
    free(positive_values);
    free(negative_values);
    free(jacobian);
    free(trial_parameters);
    return 1;

failure:
    free(values);
    free(trial_values);
    free(positive_values);
    free(negative_values);
    free(jacobian);
    free(trial_parameters);
    return 0;
}
