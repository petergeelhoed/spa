#ifndef PARSEUTIL_H
#define PARSEUTIL_H

/**
 * @file
 * @brief Private declarations for numeric input parsing.
 *
 * This header is internal to the project and is not installed as a public API.
 */

/**
 * @brief Advances a string pointer past leading ASCII whitespace.
 * @param parsechar Address of the pointer to advance; ignored if null.
 */
void skip_white(char** parsechar);

/**
 * @brief Parses a complete base-10 integer.
 * @param string Null-terminated input string.
 * @param out Receives the parsed integer on success.
 * @return 0 on success; a negative value indicates invalid input, missing
 *         digits, or a value outside the range of int.
 */
int parse_int10(const char* string, int* out);

/**
 * @brief Parses a complete floating-point number.
 * @param string Null-terminated input string.
 * @param out Receives the parsed value on success.
 * @return 0 on success; a negative value indicates invalid input, missing
 *         digits, or a range error.
 */
int parse_double(const char* string, double* out);

#endif
