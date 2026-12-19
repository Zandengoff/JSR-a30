/* jsr_memory.c -- keep the engine's fixed arena free while the .so loads.
 *
 * The engine's CApplication::MapDCMemory maps 16 MB of /dev/zero at a fixed
 * 0x20000000 and then treats that range as its own. On the Switch port a
 * virtmem reservation kept the loader's code out of the way; on Linux the
 * loader (so_util.c) asks mmap for a contiguous anonymous block, which could
 * otherwise land exactly there.
 *
 * So before loading, reserve 0x20000000..0x21000000 with a PROT_NONE guard
 * (which nothing can allocate into), and release it just before the engine
 * runs so its fixed mmap can succeed.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#include "a30.h"
#include "jsr_memory.h"
#include "util.h"

/* Older glibc/kernel headers may not know the flag even when the kernel does
 * (it appeared in Linux 4.17); the value is stable. */
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif

static void *g_guard;
static int g_prepared;
static int g_logged_absent;

/* Is [want, want+size) unmapped right now? Parsed from /proc/self/maps. */
static int range_free(uintptr_t want, size_t size) {
  FILE *f = fopen("/proc/self/maps", "r");
  if (!f)
    return 0;
  char line[512];
  int free_ok = 1;
  uintptr_t end_want = want + size;
  while (fgets(line, sizeof line, f)) {
    unsigned long start = 0, end = 0;
    if (sscanf(line, "%lx-%lx", &start, &end) != 2)
      continue;
    if ((uintptr_t)start < end_want && (uintptr_t)end > want) {
      free_ok = 0;
      break;
    }
  }
  fclose(f);
  return free_ok;
}

int jsr_memory_prepare(void) {
  if (g_prepared)
    return 1;

  const uintptr_t start = (uintptr_t)JSR_ARENA_ADDR;
  const size_t size = (size_t)JSR_ARENA_SIZE;

  if (!range_free(start, size)) {
    debugPrintf("[memory] fixed arena 0x20000000..0x21000000 is already in use\n");
    return 0;
  }

  int flags = MAP_PRIVATE | MAP_ANONYMOUS;
  void *p = mmap((void *)start, size, PROT_NONE,
                 flags | MAP_FIXED_NOREPLACE, -1, 0);
  if (p == MAP_FAILED && errno == EINVAL) {
    /* Kernel does not implement MAP_FIXED_NOREPLACE: re-check the maps and
     * only then use MAP_FIXED (the interval is free, so this cannot clobber
     * anything the process owns). */
    if (!range_free(start, size)) {
      debugPrintf("[memory] fixed arena became busy before reserving\n");
      return 0;
    }
    p = mmap((void *)start, size, PROT_NONE, flags | MAP_FIXED, -1, 0);
  }
  if (p == MAP_FAILED) {
    debugPrintf("[memory] could not reserve 0x20000000..0x21000000: %s\n",
                strerror(errno));
    return 0;
  }
  if (p != (void *)start) {
    debugPrintf("[memory] reservation landed at %p, not 0x20000000\n", p);
    munmap(p, size);
    return 0;
  }

  g_guard = p;
  g_prepared = 1;
  debugPrintf("[memory] reserved 0x20000000..0x21000000 (PROT_NONE) before "
              "loading the game; code and aliases excluded\n");
  return 1;
}

void jsr_memory_allow_engine_arena(void) {
  if (!g_guard) {
    if (g_prepared)
      return; /* already released: idempotent */
    if (!g_logged_absent++) {
      debugPrintf("[memory] no arena guard to release (prepare was not run)\n");
    }
    return;
  }
  if (munmap(g_guard, (size_t)JSR_ARENA_SIZE) != 0) {
    debugPrintf("[memory] could not release the arena guard: %s\n",
                strerror(errno));
    return;
  }
  g_guard = NULL;
  debugPrintf("[memory] arena guard released; the engine may map /dev/zero "
              "at 0x20000000\n");
}
