<<<<<<< HEAD
#include <bits/getopt_core.h>
=======
>>>>>>> 4a44139 (work)
#include <getopt.h> // IWYU pragma: keep
#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
<<<<<<< HEAD
#include <unistd.h>
=======
>>>>>>> 4a44139 (work)
#include <unistd.h> // IWYU pragma: keep

#include "libmyazi.h"
#include "parseutil.h"

const double HALF = 0.5;
void print_usage(void)
{
    printf("usage: date +%%s | azid\n\n-n <lat>\n-e <long>\n-t <gmtoffset "
           "seconds>\n");
    exit(EXIT_SUCCESS);
}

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
    int gmtoff = localNow.tm_gmtoff;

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
    double prev_epoch = -1.0;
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
        if (epoch_to_iso8601_local(azi.epoch, iso, sizeof(iso)) != 0)
        {
            exit(EXIT_FAILURE);
        }

        printf("%s %.3lf %.3lf %.3lf %.3lf\n",
               iso,
               azi.epoch,
               fmod(azi.secofday + gmtoff, SECS_IN_DAY),
               prev_epoch == -1. ? 0.0 : azi.epoch - prev_epoch,
               azi.azimuth);
        prev_epoch = azi.epoch;
    }
    return EXIT_SUCCESS;
}
