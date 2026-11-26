/* Purpose: Declare the GNU Fortran procedure for the macOS app. */
#ifndef RADIO_ARCHIVES_H
#define RADIO_ARCHIVES_H

#include <stdint.h>

void radio_archives_(const int32_t *post_cut, const int32_t *beta,
                     const int32_t *split, int32_t *base, int32_t *episodes);

#endif
