#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "libmyazi.h"
#include "parseutil.h"
#include "solar_cli.h"

/** @file
 * @brief Command-line tool for solar zenith and azimuth.
 *
 * Reads Unix timestamps from standard input and prints local seconds-of-day,
 * solar zenith, and solar azimuth for each timestamp.
 */

/** @brief Prints usage information and exits successfully. */
static void print_usage(void)
{
    printf("Calculates the position of the sun, given an epoch time.\n");
    printf("The default location is the my house.\n");
    printf("\nusage: date +%%s | azid\n\n-n <lat>\n-e <long>\n-t <gmtoffset "
           "seconds>\n");
    exit(EXIT_SUCCESS);
}

/**
 * @brief Reads epochs and prints solar zenith and azimuth.
 * @param argc Number of command-line arguments.
 * @param argv Command-line argument strings.
 * @return EXIT_SUCCESS on completion or EXIT_FAILURE for time conversion
 *         failure; malformed input returns the parser's error code.
 */
int main(int argc, char** argv)
{
    double lng;
    double lat;
    int gmtoff;
    if (solar_cli_parse_options(argc, argv, &lng, &lat, &gmtoff, print_usage) !=
        EXIT_SUCCESS)
    {
        return EXIT_FAILURE;
    }

    double epoch = 0.0;
    char line[BUF_SIZE];

    while (fgets(line, sizeof line, stdin) != NULL)
    {
        char* parseChar = line;
        skip_white(&parseChar);
        if (*parseChar == '\0')
        {
            continue;
        }

        int retVal = parse_double(parseChar, &epoch);
        if (retVal != 0)
        {
            return retVal;
        }

        struct azizen azi = {epoch, lng, lat, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
        calcazi(&azi);

        printf("%lf %lf %lf\n", fmod(azi.secofday + gmtoff, SECS_IN_DAY), azi.zenith, azi.azimuth);
    }
    return 0;
}
