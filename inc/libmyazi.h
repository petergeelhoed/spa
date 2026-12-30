#pragma once
#include <stddef.h>
#include <time.h>

/** @brief Radians per degree, used to convert between API angle units. */
extern const double RADPI;
/** @brief Number of degrees in a half-turn. */
extern const double D180;
/** @brief Number of seconds in one day. */
extern const double SECS_IN_DAY;
/** @brief Number of seconds in one minute. */
extern const double SECS_IN_MINUTE;
/** @brief Number of degrees in one hour of solar longitude. */
extern const double DEG_HOUR;
/** @brief Number of seconds in one hour. */
extern const double SECS_HOUR;
/** @brief Number of minutes in one day. */
extern const double MIN_IN_DAY;

enum
{
    /** @brief Maximum size used for input lines. */
    BUF_SIZE = 256,
    /** @brief Buffer size for formatted ISO 8601 local timestamps. */
    DATE_BUF_SIZE = 21
};

/** @brief Default longitude in degrees east. */
extern const double mylng;
/** @brief Default latitude in degrees north. */
extern const double mylat;
/** @brief Default panel azimuth in degrees. */
extern const double myPanAzi;
/** @brief Default panel zenith angle in degrees. */
extern const double myPanZen;

/**
 * @brief Inputs and calculated values for a solar-position calculation.
 *
 * Angles and geographic coordinates are in degrees. `epoch` is a Unix
 * timestamp in seconds. The panel angles describe the surface used to
 * calculate the alignment cosine.
 */
struct azizen
{
    /** @brief Unix timestamp in seconds. */
    double epoch;
    /** @brief Longitude in degrees east. */
    double lng;
    /** @brief Latitude in degrees north. */
    double lat;
    /** @brief Seconds into the UTC day, calculated by calcazi(). */
    double secofday;
    /** @brief Solar zenith angle in degrees. */
    double zenith;
    /** @brief Solar azimuth angle in degrees. */
    double azimuth;
    /** @brief Cosine of the angle between the sun and panel vectors. */
    double cos;
    /** @brief Panel azimuth angle in radians. */
    double panazi;
    /** @brief Panel zenith angle in radians. */
    double panzen;
};

/**
 * @brief Calculates the Euclidean length of a three-dimensional vector.
 * @param vec_x X component.
 * @param vec_y Y component.
 * @param vec_z Z component.
 * @return The vector length.
 */
double calculate_length(double vec_x, double vec_y, double vec_z);

/**
 * @brief Normalizes a three-dimensional vector in place.
 * @param vec_x Pointer to its X component.
 * @param vec_y Pointer to its Y component.
 * @param vec_z Pointer to its Z component.
 */
void normalize_vector(double* vec_x, double* vec_y, double* vec_z);

/**
 * @brief Calculates solar position and panel alignment.
 *
 * Reads `epoch`, `lng`, `lat`, `panazi`, and `panzen` from @p ret, then writes
 * `secofday`, `zenith`, `azimuth`, and `cos` back into that structure.
 * Geographic and solar result angles use degrees; panel angles use radians.
 *
 * @param ret Input/output solar calculation data.
 */
void calcazi(struct azizen* ret);

/**
 * @brief Formats an epoch as a local ISO 8601 timestamp.
 * @param epoch Unix timestamp in seconds.
 * @param out Destination character buffer.
 * @param out_size Size of @p out in bytes; must be at least DATE_BUF_SIZE.
 * @return 0 on success, -1 for an invalid or undersized output buffer,
 *         -2 if local time conversion fails, or -3 if formatting fails.
 */
int epoch_to_iso8601_local(time_t epoch, char* out, size_t out_size);
