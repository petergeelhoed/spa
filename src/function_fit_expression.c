#include "function_fit.h"
#include "fit_point.h"

#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** @file
 * @brief Parses, evaluates, and fits mathematical expressions.
 */

#define MAX_EXPRESSION_LENGTH 2048
#define MAX_EXPRESSION_NODES 512
#define MAX_EXPRESSION_PARAMETERS 32
#define MAX_EXPRESSION_DEPTH 64
#define MAX_FIT_ITERATIONS 200
#define MAX_IDENTIFIER_LENGTH 63U
#define PARAMETER_NAME_SIZE (MAX_IDENTIFIER_LENGTH + 1U)
#define PI_VALUE 3.14159265358979323846
#define E_VALUE 2.71828182845904523536
#define INITIAL_DAMPING 1e-3
#define FINITE_DIFFERENCE_STEP 1e-5
#define CENTRAL_DIFFERENCE_SCALE 2.0
#define NORMALIZED_GRADIENT_TOLERANCE 1e-6
#define ROUNDING_ERROR_FACTOR 32.0
#define COORDINATE_DAMPING_THRESHOLD 1.0
#define MAX_DAMPING_ATTEMPTS 24
#define MIN_DAMPING 1e-12
#define MAX_DAMPING 1e12
#define DAMPING_GROWTH 10.0
#define DAMPING_SHRINK 3.0
#define IMPROVEMENT_TOLERANCE 1e-12
#define PARAMETER_STEP_TOLERANCE 1e-8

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
    char name[PARAMETER_NAME_SIZE];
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

typedef struct
{
    double* values;
    double* trial_values;
    double* positive_values;
    double* negative_values;
    double* jacobian;
    double* trial_parameters;
} FitWorkspace;

/**
 * @brief Writes an error message into a bounded optional buffer.
 * @param error Destination buffer, or NULL to discard the message.
 * @param error_size Size of @p error in bytes.
 * @param message Message to copy.
 */
static void set_error(char* error, size_t error_size, const char* message)
{
    if (error && error_size)
    {
        size_t length = strlen(message);
        if (length >= error_size)
        {
            length = error_size - 1;
        }
        (void)memcpy(error, message, length);
        error[length] = '\0';
    }
}

/** @brief Advances the parser past whitespace. */
static void skip_space(Parser* parser)
{
    while (isspace((unsigned char)*parser->cursor))
    {
        parser->cursor++;
    }
}

/**
 * @brief Appends a syntax-tree node to the parsed expression.
 * @param parser Parser holding the expression under construction.
 * @param node Node to append.
 * @return Node index, or -1 if the expression exceeds the node limit.
 */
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

/**
 * @brief Creates and appends an operator node.
 * @param parser Parser holding the expression under construction.
 * @param type Operator or function node type.
 * @param left Index of the left or unary-argument node.
 * @param right Index of the right node, or -1 for unary nodes.
 * @return Node index, or -1 if the node limit is reached.
 */
static int make_node(Parser* parser, NodeType type, int left, int right)
{
    ExpressionNode node = {type, left, right, 0, 0.0};
    return add_node(parser, node);
}

/**
 * @brief Finds or registers a named parameter with its default value.
 * @param parser Parser holding the expression under construction.
 * @param name Parameter identifier.
 * @param length Length of @p name.
 * @return Parameter index, or -1 if the parameter limit is reached.
 */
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

/**
 * @brief Maps a supported function identifier to its syntax-tree node type.
 * @param name Function identifier.
 * @param length Length of @p name.
 * @return Corresponding node type, or NODE_NUMBER when unsupported.
 */
static NodeType function_type(const char* name, size_t length)
{
    if (length == 4 && strncmp(name, "sqrt", length) == 0)
    {
        return NODE_SQRT;
    }
    if (length == 3 && strncmp(name, "sin", length) == 0)
    {
        return NODE_SIN;
    }
    if (length == 3 && strncmp(name, "cos", length) == 0)
    {
        return NODE_COS;
    }
    if (length == 3 && strncmp(name, "tan", length) == 0)
    {
        return NODE_TAN;
    }
    if (length == 3 && strncmp(name, "exp", length) == 0)
    {
        return NODE_EXP;
    }
    if (length == 3 && strncmp(name, "log", length) == 0)
    {
        return NODE_LOG;
    }
    if (length == 3 && strncmp(name, "abs", length) == 0)
    {
        return NODE_ABS;
    }
    return NODE_NUMBER;
}

/* The recursive-descent grammar is bounded by MAX_EXPRESSION_DEPTH. */
// NOLINTBEGIN(misc-no-recursion)
static int parse_expression(Parser* parser);
static int parse_unary(Parser* parser);

/**
 * @brief Parses a parenthesized expression and consumes its closing delimiter.
 * @param parser Parser positioned at the opening parenthesis.
 * @param closing_error Message to report if the closing parenthesis is absent.
 * @return Root node index, or -1 if parsing fails.
 */
static int parse_nested_expression(Parser* parser,
                                   const char* closing_error)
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
    if (result < 0)
    {
        return -1;
    }
    skip_space(parser);
    if (*parser->cursor != ')')
    {
        set_error(parser->error, parser->error_size, closing_error);
        return -1;
    }
    parser->cursor++;
    return result;
}

/**
 * @brief Parses a finite numeric literal at the current cursor.
 * @param parser Parser positioned at the literal.
 * @return Literal node index, or -1 for invalid numbers or node overflow.
 */
static int parse_number(Parser* parser)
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

/**
 * @brief Parses a supported one-argument mathematical function call.
 * @param parser Parser positioned at the function's opening parenthesis.
 * @param name Function identifier.
 * @param length Length of @p name.
 * @return Function node index, or -1 for unsupported or malformed calls.
 */
static int parse_function_call(Parser* parser,
                               const char* name,
                               size_t length)
{
    NodeType type = function_type(name, length);
    if (type == NODE_NUMBER)
    {
        set_error(parser->error, parser->error_size,
                  "Unsupported function in expression.");
        return -1;
    }
    int argument = parse_nested_expression(
        parser, "Expected ')' after function argument.");
    if (argument < 0)
    {
        return -1;
    }
    return make_node(parser, type, argument, -1);
}

/**
 * @brief Parses a variable, constant, parameter, or function identifier.
 * @param parser Parser positioned at the start of an identifier.
 * @return Corresponding node index, or -1 if the identifier is invalid.
 */
static int parse_identifier(Parser* parser)
{
    char name[PARAMETER_NAME_SIZE];
    size_t length = 0;
    while (isalnum((unsigned char)*parser->cursor) ||
           *parser->cursor == '_')
    {
        if (length == MAX_IDENTIFIER_LENGTH)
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
        return parse_function_call(parser, name, length);
    }
    if (strcmp(name, "x") == 0)
    {
        ExpressionNode node = {NODE_X, -1, -1, 0, 0.0};
        return add_node(parser, node);
    }
    if (strcmp(name, "pi") == 0 || strcmp(name, "e") == 0)
    {
        double value = strcmp(name, "pi") == 0 ? PI_VALUE : E_VALUE;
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
    ExpressionNode node = {NODE_PARAMETER, -1, -1, (size_t)parameter, 0.0};
    return add_node(parser, node);
}

/**
 * @brief Parses a number, identifier, or parenthesized primary expression.
 * @param parser Parser positioned at the primary expression.
 * @return Root node index, or -1 if the primary expression is invalid.
 */
static int parse_primary(Parser* parser)
{
    skip_space(parser);
    if (*parser->cursor == '(')
    {
        return parse_nested_expression(
            parser, "Expected ')' in function expression.");
    }
    if (isdigit((unsigned char)*parser->cursor) || *parser->cursor == '.')
    {
        return parse_number(parser);
    }
    if (isalpha((unsigned char)*parser->cursor) || *parser->cursor == '_')
    {
        return parse_identifier(parser);
    }
    set_error(parser->error, parser->error_size,
              "Expected a number, identifier, or parenthesized expression.");
    return -1;
}

/**
 * @brief Parses a power expression with right-associative exponentiation.
 * @param parser Parser positioned at the expression.
 * @return Root node index, or -1 if parsing fails.
 */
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
        if (parser->depth == MAX_EXPRESSION_DEPTH)
        {
            set_error(parser->error, parser->error_size,
                      "Function expression is nested too deeply.");
            return -1;
        }
        parser->cursor++;
        parser->depth++;
        int right = parse_unary(parser);
        parser->depth--;
        if (right < 0)
        {
            return -1;
        }
        return make_node(parser, NODE_POWER, left, right);
    }
    return left;
}

/**
 * @brief Parses unary plus and minus operators.
 * @param parser Parser positioned at the unary expression.
 * @return Root node index, or -1 if parsing fails.
 */
static int parse_unary(Parser* parser)
{
    skip_space(parser);
    int negate = 0;
    while (*parser->cursor == '+' || *parser->cursor == '-')
    {
        if (*parser->cursor == '-')
        {
            negate = !negate;
        }
        parser->cursor++;
    }
    int operand = parse_power(parser);
    if (operand < 0 || !negate)
    {
        return operand;
    }
    return make_node(parser, NODE_NEGATE, operand, -1);
}

/**
 * @brief Parses a sequence of multiplication and division operations.
 * @param parser Parser positioned at the term.
 * @return Root node index, or -1 if parsing fails.
 */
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
        {
            type = NODE_MULTIPLY;
        }
        else if (*parser->cursor == '/')
        {
            type = NODE_DIVIDE;
        }
        else
        {
            return left;
        }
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

/**
 * @brief Parses additions and subtractions into the expression tree.
 * @param parser Parser positioned at the expression.
 * @return Root node index, or -1 if parsing fails.
 */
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
        {
            type = NODE_ADD;
        }
        else if (*parser->cursor == '-')
        {
            type = NODE_SUBTRACT;
        }
        else
        {
            return left;
        }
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
// NOLINTEND(misc-no-recursion)

/**
 * @brief Parses an expression and discovers its fitted parameters.
 * @param text Null-terminated mathematical expression.
 * @param error Optional buffer receiving a diagnostic on failure.
 * @param error_size Size of @p error in bytes.
 * @return Parsed expression, or NULL if the input is invalid or resources are
 *         unavailable.
 */
FunctionFitExpression* function_fit_parse(const char* text,
                                          char* error,
                                          size_t error_size)
{
    if (error && error_size)
    {
        error[0] = '\0';
    }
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

/** @brief Releases a parsed expression; NULL is accepted. */
void function_fit_free(FunctionFitExpression* expression)
{
    free(expression);
}

/**
 * @brief Returns the number of fitted parameters in an expression.
 * @param expression Parsed expression.
 * @return Parameter count.
 */
size_t function_fit_parameter_count(const FunctionFitExpression* expression)
{
    return expression->parameter_count;
}

/**
 * @brief Returns a parameter's name.
 * @param expression Parsed expression.
 * @param index Parameter index, less than the parameter count.
 * @return Parameter name owned by @p expression.
 */
const char* function_fit_parameter_name(const FunctionFitExpression* expression,
                                        size_t index)
{
    return expression->parameters[index].name;
}

/**
 * @brief Returns a parameter's current value.
 * @param expression Parsed expression.
 * @param index Parameter index, less than the parameter count.
 * @return Current parameter value.
 */
double function_fit_parameter_value(const FunctionFitExpression* expression,
                                    size_t index)
{
    return expression->parameters[index].value;
}

/**
 * @brief Sets a parameter's starting value before fitting.
 * @param expression Parsed expression.
 * @param name Name of an inferred parameter.
 * @param value Finite initial value.
 * @param error Optional buffer receiving a diagnostic on failure.
 * @param error_size Size of @p error in bytes.
 * @return Nonzero on success; zero if the name is unknown or already set.
 */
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

/**
 * @brief Evaluates a unary operator or function node.
 * @param type Unary node type.
 * @param argument Evaluated argument.
 * @param result Receives the finite result.
 * @return Nonzero on success; zero for invalid domains or non-unary types.
 */
static int evaluate_unary(NodeType type, double argument, double* result)
{
    switch (type)
    {
    case NODE_NEGATE:
        *result = -argument;
        break;
    case NODE_SQRT:
        if (argument < 0.0)
        {
            return 0;
        }
        *result = sqrt(argument);
        break;
    case NODE_SIN:
        *result = sin(argument);
        break;
    case NODE_COS:
        *result = cos(argument);
        break;
    case NODE_TAN:
        *result = tan(argument);
        break;
    case NODE_EXP:
        *result = exp(argument);
        break;
    case NODE_LOG:
        if (argument <= 0.0)
        {
            return 0;
        }
        *result = log(argument);
        break;
    case NODE_ABS:
        *result = fabs(argument);
        break;
    case NODE_NUMBER:
    case NODE_X:
    case NODE_PARAMETER:
    case NODE_ADD:
    case NODE_SUBTRACT:
    case NODE_MULTIPLY:
    case NODE_DIVIDE:
    case NODE_POWER:
    default:
        return 0;
    }
    return isfinite(*result);
}

/**
 * @brief Evaluates a binary arithmetic node.
 * @param type Binary operator node type.
 * @param left Evaluated left operand.
 * @param right Evaluated right operand.
 * @param result Receives the finite result.
 * @return Nonzero on success; zero for invalid operations or non-binary types.
 */
static int evaluate_binary(NodeType type,
                           double left,
                           double right,
                           double* result)
{
    switch (type)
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
        {
            return 0;
        }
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
    default:
        return 0;
    }
    return isfinite(*result);
}

// AST evaluation recurses only through the bounded expression tree.
// NOLINTBEGIN(misc-no-recursion)
/**
 * @brief Evaluates one syntax-tree node for an x value and parameter set.
 * @param expression Parsed expression containing the node.
 * @param index Node index to evaluate.
 * @param independent_variable Value substituted for x.
 * @param parameters Parameter values indexed by parameter ID.
 * @param result Receives the finite evaluation result.
 * @return Nonzero on success; zero for invalid domains or non-finite results.
 */
static int evaluate_node(const FunctionFitExpression* expression,
                         int index,
                         double independent_variable,
                         const double* parameters,
                         double* result)
{
    const ExpressionNode* node = &expression->nodes[index];
    switch (node->type)
    {
    case NODE_NUMBER:
        *result = node->number;
        return 1;
    case NODE_X:
        *result = independent_variable;
        return 1;
    case NODE_PARAMETER:
        *result = parameters[node->parameter];
        return 1;
    case NODE_NEGATE:
    case NODE_SQRT:
    case NODE_SIN:
    case NODE_COS:
    case NODE_TAN:
    case NODE_EXP:
    case NODE_LOG:
    case NODE_ABS:
    {
        double argument;
        return evaluate_node(expression, node->left, independent_variable,
                             parameters, &argument) &&
               evaluate_unary(node->type, argument, result);
    }
    case NODE_ADD:
    case NODE_SUBTRACT:
    case NODE_MULTIPLY:
    case NODE_DIVIDE:
    case NODE_POWER:
    {
        double left;
        double right;
        return evaluate_node(expression, node->left, independent_variable,
                             parameters, &left) &&
               evaluate_node(expression, node->right, independent_variable,
                             parameters, &right) &&
               evaluate_binary(node->type, left, right, result);
    }
    default:
        return 0;
    }
}
// NOLINTEND(misc-no-recursion)

/**
 * @brief Evaluates an expression using its current parameter values.
 * @param expression Parsed expression.
 * @param independent_variable Value substituted for x.
 * @param result Receives the finite result.
 * @return Nonzero on success; zero if evaluation fails.
 */
int function_fit_evaluate(const FunctionFitExpression* expression,
                          double independent_variable,
                          double* result)
{
    double parameters[MAX_EXPRESSION_PARAMETERS];
    for (size_t i = 0; i < expression->parameter_count; ++i)
    {
        parameters[i] = expression->parameters[i].value;
    }
    return evaluate_node(expression, expression->root, independent_variable,
                         parameters, result);
}

/**
 * @brief Evaluates an expression for every point and accumulates squared error.
 * @param expression Parsed expression.
 * @param points Input x/y samples.
 * @param count Number of samples.
 * @param parameters Parameter values indexed by parameter ID.
 * @param values Receives one fitted value per sample.
 * @param sum_squared_error Optional destination for total squared error.
 * @return Nonzero if all evaluations and the accumulated error are finite.
 */
static int evaluate_points(const FunctionFitExpression* expression,
                           const FitPoint* points,
                           size_t count,
                           const double* parameters,
                           double* values,
                           double* sum_squared_error)
{
    double sum = 0.0;
    for (size_t i = 0; i < count; ++i)
    {
        if (!evaluate_node(expression, expression->root, points[i].x, parameters, &values[i]))
        {
            return 0;
        }
        double residual = points[i].y - values[i];
        sum += residual * residual;
        if (!isfinite(sum))
        {
            return 0;
        }
    }
    if (sum_squared_error)
    {
        *sum_squared_error = sum;
    }
    return 1;
}

/**
 * @brief Solves a parameter-count square augmented system by elimination.
 * @param matrix In/out augmented matrix with its right-hand side in the final
 *        column.
 * @param size Active matrix size, no greater than the parameter limit.
 * @param solution Receives the solved vector.
 * @return Nonzero if all pivots and results are finite and nonzero.
 */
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
            {
                pivot = row;
            }
        }
        if (!isfinite(matrix[pivot][col]) || fpclassify(matrix[pivot][col]) == FP_ZERO)
        {
            return 0;
        }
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
            {
                matrix[row][j] -= factor * matrix[col][j];
            }
        }
    }
    for (size_t reverse = size; reverse > 0; --reverse)
    {
        size_t row = reverse - 1;
        double value = matrix[row][size];
        for (size_t col = row + 1; col < size; ++col)
        {
            value -= matrix[row][col] * solution[col];
        }
        solution[row] = value / matrix[row][row];
        if (!isfinite(solution[row]))
        {
            return 0;
        }
    }
    return 1;
}

/** @brief Releases all buffers held by a fit workspace. */
static void free_workspace(FitWorkspace* workspace)
{
    free(workspace->values);
    free(workspace->trial_values);
    free(workspace->positive_values);
    free(workspace->negative_values);
    free(workspace->jacobian);
    free(workspace->trial_parameters);
}

/**
 * @brief Allocates the temporary arrays required by the optimizer.
 * @param count Number of sample points.
 * @param parameter_count Number of fitted parameters.
 * @param workspace Receives allocated buffers; must be zero-initialized.
 * @param error Optional buffer receiving a diagnostic on failure.
 * @param error_size Size of @p error in bytes.
 * @return Nonzero on success; zero for overflow or allocation failure.
 */
static int allocate_workspace(size_t count,
                              size_t parameter_count,
                              FitWorkspace* workspace,
                              char* error,
                              size_t error_size)
{
    if (count > (size_t)-1 / parameter_count ||
        count * parameter_count > (size_t)-1 / sizeof(double))
    {
        set_error(error, error_size, "Input is too large to fit.");
        return 0;
    }

    workspace->values = malloc(count * sizeof(*workspace->values));
    workspace->trial_values = malloc(count * sizeof(*workspace->trial_values));
    workspace->positive_values =
        malloc(count * sizeof(*workspace->positive_values));
    workspace->negative_values =
        malloc(count * sizeof(*workspace->negative_values));
    workspace->jacobian =
        malloc(count * parameter_count * sizeof(*workspace->jacobian));
    workspace->trial_parameters =
        malloc(parameter_count * sizeof(*workspace->trial_parameters));
    if (!workspace->values || !workspace->trial_values ||
        !workspace->positive_values || !workspace->negative_values ||
        !workspace->jacobian || !workspace->trial_parameters)
    {
        free_workspace(workspace);
        set_error(error, error_size, "Out of memory fitting function.");
        return 0;
    }
    return 1;
}

/**
 * @brief Estimates the model Jacobian by finite differences.
 * @param expression Parsed expression.
 * @param points Input samples.
 * @param count Number of samples.
 * @param parameter_count Number of parameters.
 * @param parameters In/out parameter values; restored after each difference.
 * @param workspace Receives perturbed predictions and Jacobian values.
 * @param error Optional buffer receiving a diagnostic on failure.
 * @param error_size Size of @p error in bytes.
 * @return Nonzero if a valid derivative can be computed for every parameter.
 */
static int calculate_jacobian(const FunctionFitExpression* expression,
                              const FitPoint* points,
                              size_t count,
                              size_t parameter_count,
                              double* parameters,
                              FitWorkspace* workspace,
                              char* error,
                              size_t error_size)
{
    for (size_t j = 0; j < parameter_count; ++j)
    {
        double step =
            FINITE_DIFFERENCE_STEP * (fabs(parameters[j]) + 1.0);
        double saved = parameters[j];
        parameters[j] = saved + step;
        int positive_valid =
            evaluate_points(expression, points, count, parameters,
                            workspace->positive_values, NULL);
        parameters[j] = saved - step;
        int negative_valid =
            evaluate_points(expression, points, count, parameters,
                            workspace->negative_values, NULL);
        parameters[j] = saved;
        if (!positive_valid && !negative_valid)
        {
            set_error(error, error_size,
                      "Could not calculate a parameter derivative; check the function domain or initial values.");
            return 0;
        }
        for (size_t i = 0; i < count; ++i)
        {
            double derivative;
            if (positive_valid && negative_valid)
            {
                derivative =
                    (workspace->positive_values[i] -
                     workspace->negative_values[i]) /
                    (CENTRAL_DIFFERENCE_SCALE * step);
            }
            else if (positive_valid)
            {
                derivative =
                    (workspace->positive_values[i] - workspace->values[i]) /
                    step;
            }
            else
            {
                derivative =
                    (workspace->values[i] - workspace->negative_values[i]) /
                    step;
            }
            workspace->jacobian[(i * parameter_count) + j] = derivative;
        }
    }
    return 1;
}

/**
 * @brief Builds the Gauss-Newton normal matrix and gradient.
 * @param points Input samples.
 * @param count Number of samples.
 * @param parameter_count Number of parameters.
 * @param workspace Current predictions and Jacobian.
 * @param normal Receives the symmetric normal matrix; must start at zero.
 * @param gradient Receives the gradient; must start at zero.
 */
static void build_normal_equations(
    const FitPoint* points,
    size_t count,
    size_t parameter_count,
    const FitWorkspace* workspace,
    double normal[MAX_EXPRESSION_PARAMETERS][MAX_EXPRESSION_PARAMETERS],
    double gradient[MAX_EXPRESSION_PARAMETERS])
{
    for (size_t i = 0; i < count; ++i)
    {
        double residual = points[i].y - workspace->values[i];
        for (size_t j = 0; j < parameter_count; ++j)
        {
            double derivative_j =
                workspace->jacobian[(i * parameter_count) + j];
            gradient[j] += derivative_j * residual;
            for (size_t k = 0; k <= j; ++k)
            {
                normal[j][k] +=
                    derivative_j * workspace->jacobian[(i * parameter_count) + k];
            }
        }
    }
    for (size_t j = 0; j < parameter_count; ++j)
    {
        for (size_t k = 0; k < j; ++k)
        {
            normal[k][j] = normal[j][k];
        }
    }
}

/**
 * @brief Measures the largest correlation between a Jacobian column and residual.
 * @param parameter_count Number of fitted parameters.
 * @param normal Gauss-Newton normal matrix.
 * @param gradient Gradient for the current estimates.
 * @param sum_squared_error Current sum of squared residuals.
 * @return Largest normalized gradient component, or zero for an exact fit.
 */
static double normalized_gradient(
    size_t parameter_count,
    double normal[MAX_EXPRESSION_PARAMETERS][MAX_EXPRESSION_PARAMETERS],
    const double gradient[MAX_EXPRESSION_PARAMETERS],
    double sum_squared_error)
{
    if (fpclassify(sum_squared_error) == FP_ZERO)
    {
        return 0.0;
    }

    double largest = 0.0;
    double residual_norm = sqrt(sum_squared_error);
    for (size_t j = 0; j < parameter_count; ++j)
    {
        if (!isfinite(normal[j][j]) || !isfinite(gradient[j]))
        {
            return INFINITY;
        }
        if (normal[j][j] > 0.0)
        {
            double component = fabs(gradient[j]) / sqrt(normal[j][j]) /
                               residual_norm;
            largest = fmax(largest, component);
        }
    }
    return largest;
}

/**
 * @brief Tries individual Gauss-Newton updates when a coupled step stalls.
 * @param expression Parsed expression.
 * @param points Input samples.
 * @param count Number of samples.
 * @param parameter_count Number of fitted parameters.
 * @param parameters In/out parameter estimates.
 * @param workspace Current predictions and trial buffers.
 * @param normal Gauss-Newton normal matrix.
 * @param gradient Gradient for the current estimates.
 * @param sum_squared_error In/out sum of squared residuals.
 * @return Nonzero if a substantially improving coordinate step was accepted.
 */
static int try_coordinate_step(
    const FunctionFitExpression* expression,
    const FitPoint* points,
    size_t count,
    size_t parameter_count,
    double* parameters,
    FitWorkspace* workspace,
    double normal[MAX_EXPRESSION_PARAMETERS][MAX_EXPRESSION_PARAMETERS],
    const double gradient[MAX_EXPRESSION_PARAMETERS],
    double* sum_squared_error)
{
    size_t best_parameter = parameter_count;
    double best_value = 0.0;
    double best_error = *sum_squared_error;
    memcpy(workspace->trial_parameters, parameters,
           parameter_count * sizeof(*parameters));

    for (size_t j = 0; j < parameter_count; ++j)
    {
        if (!(normal[j][j] > 0.0) || !isfinite(normal[j][j]) ||
            !isfinite(gradient[j]))
        {
            continue;
        }
        double step_limit = 1.0 + fabs(parameters[j]);
        double delta = fmax(-step_limit,
                            fmin(step_limit, gradient[j] / normal[j][j]));
        for (int attempt = 0; attempt < MAX_DAMPING_ATTEMPTS; ++attempt)
        {
            workspace->trial_parameters[j] = parameters[j] + delta;
            double trial_error;
            if (isfinite(delta) &&
                evaluate_points(expression, points, count,
                                workspace->trial_parameters,
                                workspace->trial_values, &trial_error) &&
                trial_error < *sum_squared_error)
            {
                if (trial_error < best_error)
                {
                    best_error = trial_error;
                    best_parameter = j;
                    best_value = workspace->trial_parameters[j];
                }
                break;
            }
            delta /= DAMPING_GROWTH;
        }
        workspace->trial_parameters[j] = parameters[j];
    }

    if (best_parameter == parameter_count ||
        *sum_squared_error - best_error <=
            IMPROVEMENT_TOLERANCE * (*sum_squared_error))
    {
        return 0;
    }

    workspace->trial_parameters[best_parameter] = best_value;
    if (!evaluate_points(expression, points, count, workspace->trial_parameters,
                         workspace->trial_values, NULL))
    {
        return 0;
    }
    parameters[best_parameter] = best_value;
    *sum_squared_error = best_error;
    memcpy(workspace->values, workspace->trial_values,
           count * sizeof(*workspace->values));
    return 1;
}

/**
 * @brief Builds the augmented system for one damped Gauss-Newton step.
 * @param parameter_count Number of fitted parameters.
 * @param normal Gauss-Newton normal matrix.
 * @param gradient Gradient for the current estimates.
 * @param lambda Damping factor.
 * @param system Receives the augmented system.
 */
static void build_damped_system(
    size_t parameter_count,
    double normal[MAX_EXPRESSION_PARAMETERS][MAX_EXPRESSION_PARAMETERS],
    const double gradient[MAX_EXPRESSION_PARAMETERS],
    double lambda,
    double system[MAX_EXPRESSION_PARAMETERS][MAX_EXPRESSION_PARAMETERS + 1])
{
    for (size_t j = 0; j < parameter_count; ++j)
    {
        for (size_t k = 0; k < parameter_count; ++k)
        {
            system[j][k] = normal[j][k];
        }
        system[j][j] += lambda * (normal[j][j] + MIN_DAMPING);
        system[j][parameter_count] = gradient[j];
    }
}

/**
 * @brief Attempts damped Gauss-Newton updates until a step is accepted.
 * @param expression Parsed expression.
 * @param points Input samples.
 * @param count Number of samples.
 * @param parameter_count Number of parameters.
 * @param parameters In/out parameter estimates.
 * @param workspace Current predictions and trial buffers.
 * @param normal Normal matrix for the current estimates.
 * @param gradient Gradient for the current estimates.
 * @param lambda In/out damping factor.
 * @param sum_squared_error In/out total squared error.
 * @param accepted Receives whether an improving step was accepted.
 * @param stalled Receives whether progress stopped away from a stationary point.
 */
static void try_damped_step(
    const FunctionFitExpression* expression,
    const FitPoint* points,
    size_t count,
    size_t parameter_count,
    double* parameters,
    FitWorkspace* workspace,
    double normal[MAX_EXPRESSION_PARAMETERS][MAX_EXPRESSION_PARAMETERS],
    const double gradient[MAX_EXPRESSION_PARAMETERS],
    double* lambda,
    double* sum_squared_error,
    int* accepted,
    int* stalled)
{
    *accepted = 0;
    *stalled = 0;
    int tried_coordinates = 0;
    for (int attempt = 0; attempt < MAX_DAMPING_ATTEMPTS; ++attempt)
    {
        if (!tried_coordinates && *lambda >= COORDINATE_DAMPING_THRESHOLD)
        {
            tried_coordinates = 1;
            if (try_coordinate_step(expression, points, count, parameter_count,
                                    parameters, workspace, normal, gradient,
                                    sum_squared_error))
            {
                *lambda = INITIAL_DAMPING;
                *accepted = 1;
                return;
            }
        }
        double system[MAX_EXPRESSION_PARAMETERS]
                     [MAX_EXPRESSION_PARAMETERS + 1] = {{0}};
        double delta[MAX_EXPRESSION_PARAMETERS] = {0};
        build_damped_system(parameter_count, normal, gradient, *lambda, system);
        if (!solve_system(system, parameter_count, delta))
        {
            *lambda *= DAMPING_GROWTH;
            continue;
        }

        double max_relative_delta = 0.0;
        for (size_t j = 0; j < parameter_count; ++j)
        {
            double step_limit = 1.0 + fabs(parameters[j]);
            delta[j] = fmax(-step_limit, fmin(step_limit, delta[j]));
            workspace->trial_parameters[j] = parameters[j] + delta[j];
            max_relative_delta =
                fmax(max_relative_delta, fabs(delta[j]) / step_limit);
        }

        double trial_error;
        if (evaluate_points(expression, points, count,
                            workspace->trial_parameters,
                            workspace->trial_values, &trial_error) &&
            trial_error < *sum_squared_error)
        {
            double improvement = *sum_squared_error - trial_error;
            int small_step =
                improvement <= IMPROVEMENT_TOLERANCE * (*sum_squared_error) &&
                max_relative_delta <= PARAMETER_STEP_TOLERANCE;
            if (small_step)
            {
                if (!tried_coordinates &&
                    try_coordinate_step(expression, points, count,
                                        parameter_count, parameters, workspace,
                                        normal, gradient, sum_squared_error))
                {
                    *lambda = INITIAL_DAMPING;
                    *accepted = 1;
                }
                else
                {
                    *stalled = 1;
                }
                return;
            }
            *sum_squared_error = trial_error;
            memcpy(parameters, workspace->trial_parameters,
                   parameter_count * sizeof(*parameters));
            memcpy(workspace->values, workspace->trial_values,
                   count * sizeof(*workspace->values));
            *lambda = fmax(*lambda / DAMPING_SHRINK, MIN_DAMPING);
            *accepted = 1;
            return;
        }
        *lambda *= DAMPING_GROWTH;
    }
}

/**
 * @brief Fits expression parameters to sample points using damped least squares.
 * @param expression Parsed expression; fitted values are stored on success.
 * @param points Input x/y samples.
 * @param count Number of samples; must exceed the parameter count.
 * @param mse Receives the mean squared error on success.
 * @param iterations Receives the number of optimizer iterations.
 * @param error Optional buffer receiving a diagnostic on failure.
 * @param error_size Size of @p error in bytes.
 * @return Nonzero on convergence; zero for invalid data, allocation failure,
 *         invalid function values, or failure to converge.
 */
int function_fit_run(FunctionFitExpression* expression,
                     const FitPoint* points,
                     size_t count,
                     double* mse,
                     size_t* iterations,
                     char* error,
                     size_t error_size)
{
    const size_t parameter_count = expression->parameter_count;
    if (parameter_count == 0 || count <= parameter_count)
    {
        set_error(error, error_size,
                  "Provide more data points than fitted parameters.");
        return 0;
    }

    FitWorkspace workspace = {0};
    if (!allocate_workspace(count, parameter_count, &workspace, error,
                            error_size))
    {
        return 0;
    }

    double parameters[MAX_EXPRESSION_PARAMETERS];
    for (size_t j = 0; j < parameter_count; ++j)
    {
        parameters[j] = expression->parameters[j].value;
    }
    double sum_squared_error;
    if (!evaluate_points(expression, points, count, parameters,
                         workspace.values, &sum_squared_error))
    {
        set_error(error, error_size,
                  "Initial parameter values produce an invalid function value.");
        goto failure;
    }

    double lambda = INITIAL_DAMPING;
    int converged = 0;
    double data_scale = 0.0;
    for (size_t i = 0; i < count; ++i)
    {
        data_scale = fmax(data_scale, fabs(points[i].y));
    }
    *iterations = 0;
    for (size_t iteration = 0; iteration < MAX_FIT_ITERATIONS; ++iteration)
    {
        *iterations = iteration + 1;
        double normal[MAX_EXPRESSION_PARAMETERS]
                     [MAX_EXPRESSION_PARAMETERS] = {{0}};
        double gradient[MAX_EXPRESSION_PARAMETERS] = {0};

        if (!calculate_jacobian(expression, points, count, parameter_count,
                                parameters, &workspace, error, error_size))
        {
            goto failure;
        }
        build_normal_equations(points, count, parameter_count, &workspace,
                               normal, gradient);
        if (sqrt(sum_squared_error) / sqrt((double)count) <=
                (ROUNDING_ERROR_FACTOR * DBL_EPSILON * data_scale) ||
            normalized_gradient(parameter_count, normal, gradient,
                                sum_squared_error) <=
                NORMALIZED_GRADIENT_TOLERANCE)
        {
            converged = 1;
            break;
        }

        int accepted;
        int stalled;
        try_damped_step(expression, points, count, parameter_count, parameters,
                        &workspace, normal, gradient, &lambda,
                        &sum_squared_error, &accepted, &stalled);
        if (stalled || (!accepted && lambda > MAX_DAMPING))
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
    {
        expression->parameters[j].value = parameters[j];
    }
    *mse = sum_squared_error / (double)count;
    free_workspace(&workspace);
    return 1;

failure:
    free_workspace(&workspace);
    return 0;
}
