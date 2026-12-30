#include "solar_cli.h"

#include <getopt.h> // IWYU pragma: keep
#include <stdlib.h>
#include <time.h>

#include "libmyazi.h"
#include "parseutil.h"

/** @file
 * @brief Shared command-line option handling for the solar utilities.
 */

/**
 * @brief Loads default location/time-zone values and parses common options.
 * @param argc Argument count.
 * @param argv Argument strings.
 * @param longitude Receives the configured longitude in degrees.
 * @param latitude Receives the configured latitude in degrees.
 * @param gmtoff Receives the configured UTC offset in seconds.
 * @param print_usage Program-specific help callback, called for -h or invalid
 *                    options.
 * @return EXIT_SUCCESS on success; EXIT_FAILURE if local-time or value parsing
 *         fails. The usage callback handles help and invalid option display.
 */
int solar_cli_parse_options(int argc,
                            char** argv,
                            double* longitude,
                            double* latitude,
                            int* gmtoff,
                            void (*print_usage)(void))
{
    time_t now = time(NULL);
    struct tm local_now = {0};
    if (localtime_r(&now, &local_now) == NULL)
    {
        return EXIT_FAILURE;
    }

    *longitude = mylng;
    *latitude = mylat;
    *gmtoff = (int)local_now.tm_gmtoff;

    int opt_char;
    while ((opt_char = getopt(argc, argv, "n:e:t:h")) != -1)
    {
        switch (opt_char)
        {
        case 'e':
            if (parse_double(optarg, longitude) != 0)
            {
                return EXIT_FAILURE;
            }
            break;
        case 't':
            if (parse_int10(optarg, gmtoff) != 0)
            {
                return EXIT_FAILURE;
            }
            break;
        case 'n':
            if (parse_double(optarg, latitude) != 0)
            {
                return EXIT_FAILURE;
            }
            break;
        case 'h':
        default:
            print_usage();
        }
    }
    return EXIT_SUCCESS;
}
