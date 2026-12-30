#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h> // IWYU pragma: keep

#include "libmyazi.h"
#include "parseutil.h"

/** @file
 * @brief Command-line tool for solar position and panel alignment.
 *
 * Reads Unix timestamps from standard input and prints local seconds-of-day,
 * solar zenith, solar azimuth, and panel alignment cosine for each timestamp.
 */

/** @brief Prints usage information and exits successfully. */
static void print_usage(void)
{
    printf("Calculates the position of the sun, given an epoch time.\n");
    printf("The default location is the my house.\n");
    printf("The last column is the cosine of the angle between the\
        sun and the garage solarpanels.\n");
    printf("\nusage: date +%%s | azid\n\n-n <lat>\n-e <long>\n-t <gmtoffset "
           "seconds>\n");
    exit(EXIT_SUCCESS);
}

/**
 * @brief Reads epochs and prints solar-position and panel-alignment results.
 * @param argc Number of command-line arguments.
 * @param argv Command-line argument strings.
 * @return EXIT_SUCCESS on completion or EXIT_FAILURE for time conversion
 *         failure; malformed input returns the parser's error code.
 */
int main(int argc, char** argv)
{

    time_t now = time(NULL);
    struct tm localNow = {0};
    if (localtime_r(&now, &localNow) == NULL)
    {
        return EXIT_FAILURE;
    }
    int gmtoff = (int)localNow.tm_gmtoff;

    double lng = mylng;
    double lat = mylat;

    // Panel angles
    double panazi = myPanAzi / RADPI;
    double panzen = myPanZen / RADPI;

    double epoch = 0.0;
    int optChar;
    while ((optChar = getopt(argc, argv, "n:e:t:h")) != -1)
    {
        switch (optChar)
        {
        case 'e':
            if (parse_double(optarg, &lng))
            {
                exit(EXIT_FAILURE);
            }
            break;
        case 't':
            if (parse_int10(optarg, &gmtoff))
            {
                exit(EXIT_FAILURE);
            }
            break;
        case 'n':
            if (parse_double(optarg, &lat))
            {
                exit(EXIT_FAILURE);
            }
            break;
        case 'h':
        default:
            print_usage();
        }
    }

    char line[BUF_SIZE];

    while (fgets(line, sizeof line, stdin) != NULL)
    {
        // Trim leading whitespace
        char* parseChar = line;
        while (*parseChar && (*parseChar == ' ' || *parseChar == '\t' || *parseChar == '\r' ||
                              *parseChar == '\n'))
        {
            parseChar++;
        }
        if (*parseChar == '\0')
        {
            continue;
        }

        int retVal = parse_double(parseChar, &epoch);
        if (retVal != 0)
        {
            return retVal;
        }

        struct azizen azi = {epoch, lng, lat, 0.0, 0.0, 0.0, 0.0, panazi, panzen};
        calcazi(&azi);

        printf("%lf %lf %lf %lf \n",
               fmod(azi.secofday + gmtoff, SECS_IN_DAY),
               azi.zenith,
               azi.azimuth,
               azi.cos);
    }
    return 0;
}
