#include <getopt.h> // IWYU pragma: keep
#include <locale.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h> // IWYU pragma: keep

#include "libmyazi.h"
#include "parseutil.h"

/** @file
 * @brief Estimates local solar-noon times from input Unix timestamps.
 *
 * For each timestamp, iteratively adjusts the time until the solar azimuth
 * approaches 180 degrees and prints the local timestamp and calculation data.
 */

const double HALF = 0.5;

/**
 * @brief Formats a timestamp as local ISO 8601 date and time.
 * @param epoch Unix timestamp in seconds.
 * @param out Destination buffer.
 * @param out_size Buffer size in bytes; must hold the formatted timestamp.
 * @return 0 on success; a negative value if validation, conversion, or
 *         formatting fails.
 */
static int epoch_to_iso8601_local(time_t epoch, char* out, size_t out_size)
{
    struct tm tm_local;
    if (out == NULL || out_size < DATE_BUF_SIZE)
    {
        return -1;
    }
    if (localtime_r(&epoch, &tm_local) == NULL)
    {
        return -2;
    }
    if (strftime(out, out_size, "%Y-%m-%dT%H:%M:%S", &tm_local) == 0)
    {
        return -3;
    }
    return 0;
}

/** @brief Prints usage information and exits successfully. */
static void print_usage(void)
{
    printf("usage: date +%%s | noon\n\n-n <lat>\n-e <long>\n-t <gmtoffset "
           "seconds>\n");
    exit(EXIT_SUCCESS);
}

/**
 * @brief Reads timestamps, converges to solar noon, and prints each result.
 * @param argc Number of command-line arguments.
 * @param argv Command-line argument strings.
 * @return EXIT_SUCCESS on completion; a failure status if time conversion,
 *         timestamp formatting, or input parsing fails.
 */
int main(int argc, char** argv)
{
    (void)setlocale(LC_NUMERIC, "C");

    time_t now = time(NULL);
    struct tm localNow = {0};
    struct tm* tm_ptr = localtime_r(&now, &localNow);
    if (tm_ptr == NULL)
    {
        exit(EXIT_FAILURE);
    }
    int gmtoff = (int)localNow.tm_gmtoff;

    double lng = mylng;
    double lat = mylat;

    // Panel angles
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
    double prev_epoch = 0.0;
    int has_prev_epoch = 0;
    while (fgets(line, sizeof line, stdin) != NULL)
    {
        // Trim leading whitespace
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

        const double epsilon = 1e-3;
        struct azizen azi = {epoch, lng, lat, 0.0, 0.0, 0.0, 0.0, D180, 0.0};
        calcazi(&azi);
        double err_deg = (azi.azimuth - D180);
        double stepEpoch = 1;
        while (fabs(stepEpoch) > epsilon)
        {

            double cosz = cos(azi.zenith / RADPI);
            stepEpoch = err_deg * SECS_HOUR * cosz / DEG_HOUR;
            azi.epoch -= stepEpoch;
            calcazi(&azi);
            err_deg = azi.azimuth - D180;
        }

        char iso[DATE_BUF_SIZE];
        if (epoch_to_iso8601_local((time_t)azi.epoch, iso, sizeof(iso)) != 0)
        {
            exit(EXIT_FAILURE);
        }

        printf("%s %.3lf %.3lf %.3lf %.3lf\n",
               iso,
               azi.epoch,
               fmod(azi.secofday + gmtoff, SECS_IN_DAY),
               has_prev_epoch ? azi.epoch - prev_epoch : 0.0,
               azi.azimuth);
        prev_epoch = azi.epoch;
        has_prev_epoch = 1;
    }
    return EXIT_SUCCESS;
}
