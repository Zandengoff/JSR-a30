/* jsr_icon.c -- write the spruceOS menu artwork for this port.
 *
 * The A30 firmware has no usable `unzip`, so the launcher cannot pull artwork
 * out of the APK/OBB the way a desktop can.  This is the on-device equivalent
 * of the JGR Portable setup's menu-icon extractor.
 *
 * The Android package's own icon is the JSRF boombox mark, not the original
 * Jet Set Radio wordmark.  The original logo is present in the OBB as the
 * "Jet Set Radio" graffiti wordmark on the upsell panel (CUSTOM/upsell.png),
 * so that is what we crop and publish:
 *   ../Imgs/<game folder>.png
 *   ../Imgs/<game folder>.qoi
 * The grey panel around the logo is keyed out to transparency.
 */
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <zlib.h>

#include "a30.h"
#include "jsr_logo.h"

#define ICON_MAX_DIM 4096

static uint32_t be32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void put_be32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)(v >> 16);
  p[2] = (uint8_t)(v >> 8);
  p[3] = (uint8_t)v;
}

/* --------------------------------------------------------------- png decode */

static int paeth(int a, int b, int c) {
  int p = a + b - c;
  int pa = p > a ? p - a : a - p;
  int pb = p > b ? p - b : b - p;
  int pc = p > c ? p - c : c - p;
  return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

static uint8_t *read_file(const char *path, size_t *size) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return NULL;
  }
  long n = ftell(f);
  if (n <= 0 || n > 64L * 1024L * 1024L) {
    fclose(f);
    return NULL;
  }
  rewind(f);
  uint8_t *data = malloc((size_t)n);
  if (!data) {
    fclose(f);
    return NULL;
  }
  if (fread(data, 1, (size_t)n, f) != (size_t)n) {
    free(data);
    fclose(f);
    return NULL;
  }
  fclose(f);
  *size = (size_t)n;
  return data;
}

/* Decode a non-interlaced 8-bit RGB/RGBA PNG.  Returns RGBA8 + dimensions. */
static uint8_t *png_to_rgba(const uint8_t *png, size_t size, unsigned *width,
                            unsigned *height) {
  static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  if (size < 8 || memcmp(png, sig, 8))
    return NULL;
  size_t at = 8;
  unsigned w = 0, h = 0, depth = 0, color = 0, interlace = 0;
  uint8_t *idat = NULL;
  size_t idat_len = 0;
  int have_header = 0;

  while (at + 12 <= size) {
    uint32_t len = be32(png + at);
    const uint8_t *type = png + at + 4;
    if (len > size - at - 12)
      break;
    const uint8_t *data = png + at + 8;
    if (!memcmp(type, "IHDR", 4) && len >= 13) {
      w = be32(data);
      h = be32(data + 4);
      depth = data[8];
      color = data[9];
      interlace = data[12];
      have_header = 1;
    } else if (!memcmp(type, "IDAT", 4)) {
      uint8_t *grown = realloc(idat, idat_len + len);
      if (!grown)
        break;
      idat = grown;
      memcpy(idat + idat_len, data, len);
      idat_len += len;
    } else if (!memcmp(type, "IEND", 4)) {
      break;
    }
    at += 12u + len;
  }

  if (!have_header || !idat_len || depth != 8 || interlace != 0 || w == 0 ||
      h == 0 || w > ICON_MAX_DIM || h > ICON_MAX_DIM ||
      (color != 2 && color != 6)) {
    free(idat);
    return NULL;
  }

  unsigned channels = color == 6 ? 4 : 3;
  size_t stride = (size_t)w * channels;
  size_t raw_size = (stride + 1) * h;
  uint8_t *raw = malloc(raw_size);
  uint8_t *rgba = malloc((size_t)w * h * 4);
  uint8_t *prev = calloc(stride, 1);
  uint8_t *line = calloc(stride, 1);
  if (!raw || !rgba || !prev || !line) {
    free(raw);
    free(rgba);
    free(prev);
    free(line);
    free(idat);
    return NULL;
  }
  uLongf got = raw_size;
  if (uncompress(raw, &got, idat, idat_len) != Z_OK || got != raw_size) {
    free(raw);
    free(rgba);
    free(prev);
    free(idat);
    return NULL;
  }
  free(idat);

  for (unsigned y = 0; y < h; y++) {
    uint8_t *row = raw + (stride + 1) * y;
    uint8_t filter = row[0];
    const uint8_t *src = row + 1;
    if (filter > 4) {
      free(prev);
      free(line);
      free(raw);
      free(rgba);
      return NULL;
    }
    for (size_t x = 0; x < stride; x++) {
      int a = x >= channels ? line[x - channels] : 0;
      int b = prev[x];
      int c = x >= channels ? prev[x - channels] : 0;
      int v = src[x];
      if (filter == 1)
        v += a;
      else if (filter == 2)
        v += b;
      else if (filter == 3)
        v += (a + b) / 2;
      else if (filter == 4)
        v += paeth(a, b, c);
      line[x] = (uint8_t)v;
    }
    for (unsigned x = 0; x < w; x++) {
      uint8_t *out = rgba + ((size_t)y * w + x) * 4;
      const uint8_t *p = line + (size_t)x * channels;
      out[0] = p[0];
      out[1] = p[1];
      out[2] = p[2];
      out[3] = channels == 4 ? p[3] : 255;
    }
    memcpy(prev, line, stride);
  }
  free(prev);
  free(line);
  free(raw);
  *width = w;
  *height = h;
  return rgba;
}

/* -------------------------------------------------------------- png encode */

static int png_chunk(FILE *f, const char *type, const uint8_t *data,
                     uint32_t len) {
  uint8_t head[8], crc[4];
  put_be32(head, len);
  memcpy(head + 4, type, 4);
  if (fwrite(head, 1, sizeof head, f) != sizeof head)
    return -1;
  if (len && fwrite(data, 1, len, f) != len)
    return -1;
  uLong sum = crc32(0L, (const Bytef *)type, 4);
  if (len)
    sum = crc32(sum, data, len);
  put_be32(crc, (uint32_t)sum);
  return fwrite(crc, 1, sizeof crc, f) == sizeof crc ? 0 : -1;
}

static int write_png(const char *path, unsigned w, unsigned h,
                     const uint8_t *rgba) {
  size_t stride = (size_t)w * 4;
  size_t raw_size = (stride + 1) * h;
  uint8_t *raw = malloc(raw_size);
  uLongf zlen = compressBound(raw_size);
  uint8_t *z = malloc(zlen);
  if (!raw || !z) {
    free(raw);
    free(z);
    return -1;
  }
  for (unsigned y = 0; y < h; y++) {
    uint8_t *row = raw + (stride + 1) * y;
    row[0] = 0;
    memcpy(row + 1, rgba + (size_t)y * stride, stride);
  }
  if (compress2(z, &zlen, raw, raw_size, 6) != Z_OK) {
    free(raw);
    free(z);
    return -1;
  }
  free(raw);

  static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  uint8_t ihdr[13];
  put_be32(ihdr, w);
  put_be32(ihdr + 4, h);
  ihdr[8] = 8;
  ihdr[9] = 6; /* RGBA */
  ihdr[10] = ihdr[11] = ihdr[12] = 0;

  FILE *f = fopen(path, "wb");
  int ok = f && fwrite(sig, 1, sizeof sig, f) == sizeof sig &&
           png_chunk(f, "IHDR", ihdr, sizeof ihdr) == 0 &&
           png_chunk(f, "IDAT", z, (uint32_t)zlen) == 0 &&
           png_chunk(f, "IEND", NULL, 0) == 0;
  if (f && fclose(f))
    ok = 0;
  free(z);
  return ok ? 0 : -1;
}

static int write_qoi(const char *path, unsigned w, unsigned h,
                     const uint8_t *rgba) {
  FILE *f = fopen(path, "wb");
  if (!f)
    return -1;
  uint8_t header[14] = {'q', 'o', 'i', 'f', 0, 0, 0, 0, 0, 0, 0, 0, 4, 0};
  put_be32(header + 4, w);
  put_be32(header + 8, h);
  int ok = fwrite(header, 1, sizeof header, f) == sizeof header;
  for (size_t i = 0; ok && i < (size_t)w * h; i++) {
    uint8_t op[5] = {0xff, rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2],
                     rgba[i * 4 + 3]};
    ok = fwrite(op, 1, sizeof op, f) == sizeof op;
  }
  static const uint8_t end[8] = {0, 0, 0, 0, 0, 0, 0, 1};
  if (ok && fwrite(end, 1, sizeof end, f) != sizeof end)
    ok = 0;
  if (fclose(f))
    ok = 0;
  return ok ? 0 : -1;
}

/* Existing artwork from an older build was the 96x96 APK icon. */
static int existing_png_is_logo(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return 0;
  uint8_t head[24];
  size_t got = fread(head, 1, sizeof head, f);
  fclose(f);
  static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  if (got < 24 || memcmp(head, sig, 8) || be32(head + 12) != 0x49484452u)
    return 0;
  unsigned w = be32(head + 16);
  unsigned h = be32(head + 20);
  /* Current artwork is a 304x291 crop (upsell wordmark, bottom border
   * trimmed).  Older 304x298 icons still carry the white edge. */
  return w == 304 && h <= 291;
}

/* --------------------------------------------------------------- entrypoint */

int jsr_icon_ensure(const char *dir) {
  if (!dir || !*dir)
    return 0;

  const char *base = strrchr(dir, '/');
  base = base && base[1] ? base + 1 : dir;
  char folder[256];
  snprintf(folder, sizeof folder, "%s", base);

  char imgs[2 * PATH_MAX];
  snprintf(imgs, sizeof imgs, "%s/../Imgs", dir);
  size_t path_len = strlen(imgs) + strlen(folder) + 8;
  char *png_path = malloc(path_len);
  char *qoi_path = malloc(path_len);
  if (!png_path || !qoi_path) {
    free(png_path);
    free(qoi_path);
    return 0;
  }
  snprintf(png_path, path_len, "%s/%s.png", imgs, folder);
  snprintf(qoi_path, path_len, "%s/%s.qoi", imgs, folder);

  if (existing_png_is_logo(png_path)) {
    free(png_path);
    free(qoi_path);
    return 0; /* already published */
  }

  char source[2 * PATH_MAX];
  snprintf(source, sizeof source, "%s/data/files/CUSTOM/upsell.png", dir);
  size_t png_size = 0;
  uint8_t *png = read_file(source, &png_size);
  if (!png) {
    jsr_log("[icon] %s is missing; keeping the existing menu artwork", source);
    free(png_path);
    free(qoi_path);
    return 0;
  }

  unsigned w = 0, h = 0;
  uint8_t *rgba = png_to_rgba(png, png_size, &w, &h);
  free(png);
  if (!rgba) {
    jsr_log("[icon] could not decode %s", source);
    free(png_path);
    free(qoi_path);
    return 0;
  }

  unsigned cw = 0, ch = 0;
  uint8_t *logo = jsr_logo_crop_upsell(rgba, w, h, &cw, &ch);
  free(rgba);
  if (!logo) {
    free(png_path);
    free(qoi_path);
    return 0;
  }

  if (mkdir(imgs, 0777) < 0 && errno != EEXIST) {
    jsr_log("[icon] cannot create %s: %s", imgs, strerror(errno));
    free(logo);
    free(png_path);
    free(qoi_path);
    return 0;
  }

  int png_ok = write_png(png_path, cw, ch, logo) == 0;
  int qoi_ok = write_qoi(qoi_path, cw, ch, logo) == 0;
  free(logo);

  if (png_ok)
    jsr_log("[icon] wrote %s%s", png_path, qoi_ok ? " and .qoi" : "");
  else
    jsr_log("[icon] could not write %s", png_path);
  free(png_path);
  free(qoi_path);
  return png_ok ? 1 : 0;
}
