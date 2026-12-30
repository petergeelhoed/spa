#ifndef LIBMYAZI_INTERNAL_H
#define LIBMYAZI_INTERNAL_H

#include <stddef.h>
#include <time.h>

#include "libmyazi.h"

/**
 * @brief Formats an epoch as a local ISO 8601 timestamp.
 * @param epoch Unix timestamp in seconds.
 * @param out Destination character buffer.
 * @param out_size Size of @p out in bytes; must be at least DATE_BUF_SIZE.
 * @return 0 on success, -1 for an invalid or undersized output buffer,
 *         -2 if local time conversion fails, or -3 if formatting fails.
 */
int epoch_to_iso8601_local(time_t epoch, char* out, size_t out_size);

#endif
