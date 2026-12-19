/* Shared wordmark extraction for the A30 port.
 *
 * The Android package's icon is the JSRF boombox, not the original Jet Set
 * Radio wordmark.  The wordmark is painted on the upsell panel in the game's
 * data (CUSTOM/upsell.png); this crops it, keys the panel colour and removes
 * the panel border.  Both the setup screen and the spruceOS menu icon use
 * this so the artwork is generated identically at run time.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "jsr_logo.h"

/* The upsell panel is a fixed 1280x720 layout: the wordmark occupies the
 * upper-left area.  Fractions keep this working if the panel is scaled. */
static uint8_t *crop_logo(const uint8_t *src, unsigned sw, unsigned sh,
                          unsigned *out_w, unsigned *out_h) {
  int x0 = (int)((uint64_t)sw * 224u / 1280u);
  int y0 = (int)((uint64_t)sh * 43u / 720u);
  int x1 = (int)((uint64_t)sw * 528u / 1280u);
  int y1 = (int)((uint64_t)sh * 341u / 720u);
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > (int)sw) x1 = (int)sw;
  if (y1 > (int)sh) y1 = (int)sh;
  unsigned w = (unsigned)(x1 - x0), h = (unsigned)(y1 - y0);
  if (!w || !h)
    return NULL;

  uint8_t *out = malloc((size_t)w * h * 4);
  if (!out)
    return NULL;
  for (unsigned y = 0; y < h; y++)
    memcpy(out + (size_t)y * w * 4, src + ((size_t)(y0 + y) * sw + x0) * 4,
           (size_t)w * 4);
  *out_w = w;
  *out_h = h;
  return out;
}

/* Key out the flat upsell-panel colour, flood-filled from the border so the
 * logo's white outline and internal highlights survive. */
static void key_background(uint8_t *rgba, unsigned w, unsigned h) {
  size_t n = (size_t)w * h;
  int *stack = malloc(n * sizeof *stack);
  uint8_t *seen = calloc(n, 1);
  if (!stack || !seen) {
    free(stack);
    free(seen);
    return;
  }
  uint8_t br = rgba[0], bg = rgba[1], bb = rgba[2];
  size_t top = 0;
#define PUSH(x, y)                                                             \
  do {                                                                         \
    size_t _i = (size_t)(y) * w + (size_t)(x);                                 \
    if (!seen[_i]) { seen[_i] = 1; stack[top++] = (int)_i; }                   \
  } while (0)
  for (unsigned x = 0; x < w; x++) {
    PUSH(x, 0);
    PUSH(x, h - 1);
  }
  for (unsigned y = 0; y < h; y++) {
    PUSH(0, y);
    PUSH(w - 1, y);
  }
  while (top) {
    size_t i = (size_t)stack[--top];
    uint8_t *p = rgba + i * 4;
    int dr = (int)p[0] - br, dg = (int)p[1] - bg, db = (int)p[2] - bb;
    int adr = dr < 0 ? -dr : dr, adg = dg < 0 ? -dg : dg,
        adb = db < 0 ? -db : db;
    if (adr > 26 || adg > 26 || adb > 26)
      continue;
    p[3] = 0;
    int x = (int)(i % w), y = (int)(i / w);
    if (x > 0) PUSH(x - 1, y);
    if (x + 1 < (int)w) PUSH(x + 1, y);
    if (y > 0) PUSH(x, y - 1);
    if (y + 1 < (int)h) PUSH(x, y + 1);
  }
#undef PUSH
  free(stack);
  free(seen);
}

/* Drop bottom rows that are mostly near-white (the upsell panel's border
 * survives the grey key).  Also drop fully transparent rows. */
static void trim_bottom(uint8_t *rgba, unsigned w, unsigned *h) {
  while (*h > 0) {
    unsigned y = *h - 1, opaque = 0, white = 0;
    for (unsigned x = 0; x < w; x++) {
      const uint8_t *p = rgba + ((size_t)y * w + x) * 4;
      if (!p[3])
        continue;
      opaque++;
      int mx = p[0] > p[1] ? (p[0] > p[2] ? p[0] : p[2])
                           : (p[1] > p[2] ? p[1] : p[2]);
      int mn = p[0] < p[1] ? (p[0] < p[2] ? p[0] : p[2])
                           : (p[1] < p[2] ? p[1] : p[2]);
      if (mn > 225 && mx - mn < 20)
        white++;
    }
    if (!opaque || white * 100u >= opaque * 80u)
      (*h)--;
    else
      break;
  }
}

/* The bottom-right corner keeps a bright, low-saturation strip from the
 * panel border after the grey key.  Clear only that corner so the coloured
 * logo (including its bottom arrow) is untouched. */
static void clean_bottom_right(uint8_t *rgba, unsigned w, unsigned h) {
  unsigned y0 = h > 12 ? h - 12 : 0;
  for (unsigned y = y0; y < h; y++) {
    for (unsigned x = w / 2; x < w; x++) {
      uint8_t *p = rgba + ((size_t)y * w + x) * 4;
      if (!p[3])
        continue;
      int mx = p[0] > p[1] ? (p[0] > p[2] ? p[0] : p[2])
                           : (p[1] > p[2] ? p[1] : p[2]);
      int mn = p[0] < p[1] ? (p[0] < p[2] ? p[0] : p[2])
                           : (p[1] < p[2] ? p[1] : p[2]);
      if (mn > 140 && mx - mn < 25)
        p[3] = 0;
    }
  }
}

uint8_t *jsr_logo_crop_upsell(const uint8_t *rgba, unsigned width,
                              unsigned height, unsigned *out_width,
                              unsigned *out_height) {
  if (!rgba || !width || !height)
    return NULL;
  unsigned cw = 0, ch = 0;
  uint8_t *logo = crop_logo(rgba, width, height, &cw, &ch);
  if (!logo)
    return NULL;
  key_background(logo, cw, ch);
  trim_bottom(logo, cw, &ch);
  clean_bottom_right(logo, cw, ch);
  if (!cw || !ch) {
    free(logo);
    return NULL;
  }
  *out_width = cw;
  *out_height = ch;
  return logo;
}
