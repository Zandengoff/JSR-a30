#ifndef JSR_ZIP_H
#define JSR_ZIP_H
#include <stddef.h>
#include <stdint.h>

typedef void (*jsr_zip_progress)(unsigned long long done,
                                 unsigned long long total,
                                 const char *name, void *user);

/* Extract every file from a ZIP (the game OBB) into dest.  max_entries > 0
 * stops early (used by tests).  Returns 0 on success. */
int jsr_zip_extract(const char *zip_path, const char *dest,
                    jsr_zip_progress progress, void *user, int max_entries);

/* Read one named entry fully into memory (for setup artwork). */
uint8_t *jsr_zip_read(const char *zip_path, const char *entry, size_t *size);

#endif
