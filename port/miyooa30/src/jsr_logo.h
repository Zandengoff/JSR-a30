#ifndef JSR_LOGO_H
#define JSR_LOGO_H

#include <stdint.h>

/* Crop the Jet Set Radio wordmark out of the game's upsell panel and key the
 * flat panel colour to alpha.  Returns malloc'd RGBA8, or NULL. */
uint8_t *jsr_logo_crop_upsell(const uint8_t *rgba, unsigned width,
                              unsigned height, unsigned *out_width,
                              unsigned *out_height);

#endif
