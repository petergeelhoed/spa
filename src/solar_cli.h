#ifndef SOLAR_CLI_H
#define SOLAR_CLI_H

/**
 * @file
 * @brief Private shared setup declarations for the solar command-line tools.
 */

int solar_cli_parse_options(int argc,
                            char** argv,
                            double* longitude,
                            double* latitude,
                            int* gmtoff,
                            void (*print_usage)(void));

#endif
