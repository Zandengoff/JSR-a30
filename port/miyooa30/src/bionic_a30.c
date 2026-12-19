/* bionic_a30.c -- the bionic (Android armeabi-v7a) libc surface the game sees.
 *
 * The host is 32-bit ARM glibc, the engine is Android bionic.  This file owns
 * the boundaries where the two differ:
 *   - Android paths (/data/data/<pkg>/..., /sdcard/...) -> <g_data_path>/...
 *   - struct stat (104 bytes) and struct dirent (280 bytes) layouts
 *   - bionic's 4-byte pthread objects (a heap glibc object behind each slot)
 *   - bionic __sF[]/stderr and the stdio family
 *   - the engine's fixed /dev/zero arena at 0x20000000
 *   - the C++/bionic odds and ends (__cxa_guard, operator new, stack guard...)
 *
 * No float or double crosses any of these functions, so they keep the
 * default (hard-float) calling convention, which is identical for integer and
 * pointer arguments.  MIT.
 */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include "a30.h"
#include "bionic_a30.h"
#include "dcr_path.h"

/* Declared by glibc's <cxxabi.h>, which is a C++ header; the ABI function
 * itself is a plain C symbol. */
extern int __cxa_atexit(void (*fn)(void *), void *arg, void *dso);

#define JSR_ANDROID_PKG "/data/data/" JSR_PACKAGE
#define JSR_ANDROID_FILES JSR_ANDROID_PKG "/files"

/* Largest translated path we build; g_data_path is 512 bytes. */
#define JSR_PATH_MAX 1024

/* ======================= bionic stdio stream table ======================= */

/* bionic's __sF[] and stderr live here.  sF[0..2] are stdin/stdout/stderr. */
char jsr_sf_fake[3 * JSR_BIONIC_FILE_SIZE];
FILE *jsr_stderr_fake;

static int stream_is_fake(const FILE *f) {
  uintptr_t off = (uintptr_t)f - (uintptr_t)jsr_sf_fake;
  return off < sizeof(jsr_sf_fake);
}

/* A FILE* the engine passes may point inside the fake __sF[] array; map it to
 * the real host stream.  NULL is passed through: fflush(NULL) means "all". */
static FILE *stream_real(FILE *f) {
  if (f && stream_is_fake(f)) {
    uintptr_t off = (uintptr_t)f - (uintptr_t)jsr_sf_fake;
    switch (off / JSR_BIONIC_FILE_SIZE) {
    case 0:
      return stdin;
    case 1:
      return stdout;
    case 2:
      return stderr;
    default:
      break;
    }
  }
  return f;
}

/* ============================ path translation ============================ */

const char *jsr_data_base(void) { return JSR_ANDROID_FILES "/"; }

const char *dcr_game_root(void) { return g_data_path; }

/* `p` begins with `pre` followed by a separator or end -> the tail without
 * that separator; NULL otherwise.  "files" must not match "files2". */
static const char *after_prefix(const char *p, const char *pre) {
  size_t n = strlen(pre);
  if (strncmp(p, pre, n) != 0)
    return NULL;
  const char *t = p + n;
  if (*t == 0)
    return t;
  if (*t == '/')
    return t + 1;
  return NULL;
}

/* <g_data_path>[/sub][/tail], collapsing a trailing slash on the root. */
static void join_root(char *out, size_t cap, const char *sub, const char *tail) {
  size_t gl = strlen(g_data_path);
  size_t o;
  while (gl > 1 && g_data_path[gl - 1] == '/')
    gl--;
  o = (size_t)snprintf(out, cap, "%.*s", (int)gl, g_data_path);
  if (o < cap && sub && *sub)
    o += (size_t)snprintf(out + o, cap - o, "/%s", sub);
  if (o < cap && tail && *tail) {
    size_t tl = strlen(tail);
    while (tl && tail[tl - 1] == '/')
      tl--;
    if (tl)
      o += (size_t)snprintf(out + o, cap - o, "/%.*s", (int)tl, tail);
  }
}

/* The shared-storage roots the engine might use, longest first. */
static const char *const k_shared[] = {
    "/storage/emulated/0", "/storage/emulated/legacy", "/storage/sdcard0",
    "/sdcard",             "/mnt/sdcard",              "/mnt/extSdCard",
    NULL,
};

const char *jsr_translate_path(const char *path, char *out, size_t cap) {
  if (!path || !path[0] || !out || cap == 0)
    return path;

  /* Relative paths and the kernel's synthetic filesystems are left alone. */
  if (path[0] != '/')
    return path;
  if (!strncmp(path, "/dev/", 5) || !strncmp(path, "/proc/", 6) ||
      !strncmp(path, "/sys/", 5) || !strcmp(path, "/dev") || !strcmp(path, "/proc") ||
      !strcmp(path, "/sys"))
    return path;
  if (!g_data_path[0])
    return path;

  const char *t;

  /* The app's internal files directory -- what getBasePath() hands the engine. */
  if ((t = after_prefix(path, JSR_ANDROID_FILES))) {
    join_root(out, cap, "data/files", t);
    return out;
  }
  /* The rest of internal storage: /data/data/<pkg>/cache, shared_prefs, ... */
  if ((t = after_prefix(path, JSR_ANDROID_PKG))) {
    join_root(out, cap, "data", t);
    return out;
  }
  /* External/shared storage: strip the root, keep the rest under the game dir. */
  for (int i = 0; k_shared[i]; i++) {
    if ((t = after_prefix(path, k_shared[i]))) {
      join_root(out, cap, "", t);
      return out;
    }
  }

  return path;
}

/* The inverse, for getcwd(): a host path under the game folder is reported the
 * way Android would have named it.  Returns 1 if it translated. */
static int translate_back(const char *host, char *out, size_t cap) {
  size_t gl = strlen(g_data_path);
  const char *tail, *t;
  while (gl > 1 && g_data_path[gl - 1] == '/')
    gl--;
  if (!gl || strncmp(host, g_data_path, gl) != 0)
    return 0;
  if (host[gl] != '/' && host[gl] != 0)
    return 0; /* g_data_path is a prefix of a longer name, not a parent */
  tail = host + gl;
  if ((t = after_prefix(tail, "/data/files")))
    snprintf(out, cap, JSR_ANDROID_FILES "%s%s", *t ? "/" : "", t);
  else if ((t = after_prefix(tail, "/data")))
    snprintf(out, cap, JSR_ANDROID_PKG "%s%s", *t ? "/" : "", t);
  else
    snprintf(out, cap, "/sdcard%s", tail);
  return 1;
}

/* The one place a path is translated for an actual syscall. */
static const char *host_path(const char *path, char *buf, size_t cap) {
  return jsr_translate_path(path, buf, cap);
}

/* ================================= stat =================================== */

int jsr_bionic_stat(const char *path, void *out) {
  struct stat64 st;
  char buf[JSR_PATH_MAX];
  jsr_b_stat b;
  const char *real;
  int64_t size;

  if (!path || !out) {
    errno = EFAULT;
    return -1;
  }
  real = host_path(path, buf, sizeof buf);
  /* stat64: bionic's st_size is 64-bit, and a 32-bit host stat would fail
   * with EOVERFLOW on files bigger than 2 GB. */
  if (stat64(real, &st) != 0)
    return -1;

  memset(&b, 0, sizeof b);
  size = (int64_t)st.st_size;
  b.st_dev = (uint64_t)st.st_dev;
  b.__st_ino = (uint32_t)st.st_ino;
  b.st_ino = (uint64_t)st.st_ino;
  b.st_mode = (uint32_t)st.st_mode;
  b.st_nlink = (uint32_t)(st.st_nlink ? st.st_nlink : 1);
  /* An Android app's files are owned by its uid; the engine never checks it,
   * but 10123 is what the rest of this runtime reports. */
  b.st_uid = 10123;
  b.st_gid = 10123;
  b.st_rdev = (uint64_t)st.st_rdev;
  b.st_size = size;
  b.st_blksize = 4096;
  b.st_blocks = (uint64_t)((size + 511) / 512);
  b.st_atim.tv_sec = (int32_t)st.st_atime;
  b.st_mtim.tv_sec = (int32_t)st.st_mtime;
  b.st_ctim.tv_sec = (int32_t)st.st_ctime;
  /* memcpy: the engine's buffer need not be 8-byte aligned. */
  memcpy(out, &b, sizeof b);
  return 0;
}

/* =============================== directories ============================== */

typedef struct {
  DIR *dir;
  jsr_b_dirent ent;
} jsr_dir;

void *jsr_bionic_opendir(const char *path) {
  char buf[JSR_PATH_MAX];
  const char *real;
  DIR *d;
  jsr_dir *w;

  if (!path) {
    errno = EFAULT;
    return NULL;
  }
  real = host_path(path, buf, sizeof buf);
  d = opendir(real);
  if (!d) {
    static int logged;
    if (logged++ < 16)
      jsr_log("[io] opendir(%s) -> %s: %s", path, real, strerror(errno));
    return NULL;
  }
  w = calloc(1, sizeof *w);
  if (!w) {
    closedir(d);
    errno = ENOMEM;
    return NULL;
  }
  w->dir = d;
  return w;
}

void *jsr_bionic_readdir(void *dir) {
  jsr_dir *w = dir;
  struct dirent64 *e;

  if (!w || !w->dir) {
    errno = EBADF;
    return NULL;
  }
  /* readdir64: 64-bit inode numbers exist on several host filesystems, and a
   * 32-bit readdir fails those directories with EOVERFLOW. */
  e = readdir64(w->dir);
  if (!e)
    return NULL;
  memset(&w->ent, 0, sizeof w->ent);
  w->ent.d_ino = e->d_ino ? (uint64_t)e->d_ino : 1;
  w->ent.d_reclen = (unsigned short)sizeof w->ent;
#ifdef _DIRENT_HAVE_D_TYPE
  w->ent.d_type = e->d_type;
#else
  w->ent.d_type = DT_UNKNOWN;
#endif
  snprintf(w->ent.d_name, sizeof w->ent.d_name, "%s", e->d_name);
  return &w->ent;
}

int jsr_bionic_closedir(void *dir) {
  jsr_dir *w = dir;
  int r;
  if (!w)
    return -1;
  r = closedir(w->dir);
  free(w);
  return r;
}

/* ============================ fd / path calls ============================= */

int jsr_bionic_open(const char *path, int flags, ...) {
  char buf[JSR_PATH_MAX];
  const char *real;
  mode_t mode = 0;

  if (flags & O_CREAT) {
    va_list ap;
    va_start(ap, flags);
    mode = (mode_t)va_arg(ap, int);
    va_end(ap);
  }
  if (!path) {
    errno = EFAULT;
    return -1;
  }
  real = host_path(path, buf, sizeof buf);
  return open(real, flags, mode);
}

int jsr_bionic_close(int fd) {
  /* Keep the host's stdio alive even if the engine closes "its" fd 0..2. */
  if (fd >= 0 && fd <= 2)
    return 0;
  return close(fd);
}

int jsr_bionic_mkdir(const char *path, unsigned mode) {
  char buf[JSR_PATH_MAX];
  const char *real;

  if (!path) {
    errno = EFAULT;
    return -1;
  }
  real = host_path(path, buf, sizeof buf);
  return mkdir(real, mode ? (mode_t)mode : 0777);
}

int jsr_bionic_remove(const char *path) {
  char buf[JSR_PATH_MAX];
  const char *real;

  if (!path) {
    errno = EFAULT;
    return -1;
  }
  real = host_path(path, buf, sizeof buf);
  return remove(real);
}

int jsr_bionic_chdir(const char *path) {
  char buf[JSR_PATH_MAX];
  const char *real;

  if (!path) {
    errno = EFAULT;
    return -1;
  }
  real = host_path(path, buf, sizeof buf);
  return chdir(real);
}

char *jsr_bionic_getcwd(char *buf, size_t size) {
  char android[JSR_PATH_MAX];
  char *r = getcwd(buf, size);

  if (!r)
    return NULL;
  if (buf && translate_back(r, android, sizeof android)) {
    size_t n = strlen(android) + 1;
    if (n > size) {
      errno = ERANGE;
      return NULL;
    }
    memcpy(buf, android, n);
    r = buf;
  }
  return r;
}

/* ================================ stdio =================================== */

/* A 64 KiB read buffer for each engine-opened read-only FILE, freed again at
 * close.  The table is small; a file opened past it simply keeps stdio's own
 * buffer. */
#define JSR_RBUF_COUNT 64
#define JSR_RBUF_SIZE (256u * 1024u)

static struct {
  FILE *f;
  void *buf;
} g_rbufs[JSR_RBUF_COUNT];
static pthread_mutex_t g_rbuf_lock = PTHREAD_MUTEX_INITIALIZER;

static int rbuf_track(FILE *f) {
  int slot = -1;
  pthread_mutex_lock(&g_rbuf_lock);
  for (int i = 0; i < JSR_RBUF_COUNT; i++)
    if (!g_rbufs[i].f) {
      slot = i;
      g_rbufs[i].f = f;
      break;
    }
  pthread_mutex_unlock(&g_rbuf_lock);
  return slot;
}

static void rbuf_set(int slot, void *buf) {
  pthread_mutex_lock(&g_rbuf_lock);
  g_rbufs[slot].buf = buf;
  pthread_mutex_unlock(&g_rbuf_lock);
}

static void *rbuf_untrack(FILE *f) {
  void *buf = NULL;
  pthread_mutex_lock(&g_rbuf_lock);
  for (int i = 0; i < JSR_RBUF_COUNT; i++)
    if (g_rbufs[i].f == f) {
      buf = g_rbufs[i].buf;
      g_rbufs[i].f = NULL;
      g_rbufs[i].buf = NULL;
      break;
    }
  pthread_mutex_unlock(&g_rbuf_lock);
  return buf;
}

FILE *jsr_bionic_fopen(const char *path, const char *mode) {
  char buf[JSR_PATH_MAX];
  const char *real;
  FILE *f;
  int rdonly;

  if (!path || !mode) {
    errno = EINVAL;
    return NULL;
  }
  real = host_path(path, buf, sizeof buf);
  f = fopen(real, mode);
  if (f && mode[0] == 'r' && !strchr(mode, '+')) {
#ifdef POSIX_FADV_SEQUENTIAL
    (void)posix_fadvise(fileno(f), 0, 0, POSIX_FADV_SEQUENTIAL);
#endif
  }
  if (!f) {
    static int logged;
    if (logged++ < 16)
      jsr_log("[io] fopen(%s) -> %s: %s", path, real, strerror(errno));
    return NULL;
  }
  rdonly = mode[0] == 'r' && !strchr(mode, '+');
  if (rdonly) {
    int slot = rbuf_track(f);
    if (slot >= 0) {
      void *mem = malloc(JSR_RBUF_SIZE);
      if (mem) {
        if (setvbuf(f, (char *)mem, _IOFBF, JSR_RBUF_SIZE) == 0) {
          rbuf_set(slot, mem);
        } else {
          free(mem);
          rbuf_untrack(f);
        }
      } else {
        rbuf_untrack(f);
      }
    }
  }
  return f;
}

int jsr_bionic_fflush(FILE *f) { return fflush(stream_real(f)); }

int jsr_bionic_fclose(FILE *f) {
  FILE *s = stream_real(f);
  void *mem;
  int r;

  if (!s) {
    errno = EINVAL;
    return -1;
  }
  mem = rbuf_untrack(f);
  /* Closing the fake stdio would detach the host's own output; flush it. */
  if (f && stream_is_fake(f)) {
    r = fflush(s);
    free(mem);
    return r;
  }
  r = fclose(s);
  free(mem);
  return r;
}

size_t jsr_bionic_fread(void *p, size_t size, size_t n, FILE *f) {
  return fread(p, size, n, stream_real(f));
}

size_t jsr_bionic_fwrite(const void *p, size_t size, size_t n, FILE *f) {
  FILE *s = stream_real(f);

  if (!p || size == 0 || n == 0)
    return 0;
  /* The engine occasionally hands over an unaligned buffer; glibc's NEON
   * fwrite path can fault on those, so copy it first. */
  if ((uintptr_t)p & 7) {
    size_t total;
    void *tmp;
    size_t r;
    if (n > (size_t)-1 / size)
      return 0;
    total = size * n;
    tmp = malloc(total ? total : 1);
    if (!tmp)
      return 0;
    memcpy(tmp, p, total);
    r = fwrite(tmp, size, n, s);
    free(tmp);
    return r;
  }
  return fwrite(p, size, n, s);
}

int jsr_bionic_fseek(FILE *f, long off, int whence) {
  return fseek(stream_real(f), off, whence);
}

long jsr_bionic_ftell(FILE *f) { return ftell(stream_real(f)); }

int jsr_bionic_fputc(int c, FILE *f) { return fputc(c, stream_real(f)); }

int jsr_bionic_fputs(const char *s, FILE *f) { return fputs(s, stream_real(f)); }

int jsr_bionic_fprintf(FILE *f, const char *fmt, ...) {
  va_list ap;
  int r;
  va_start(ap, fmt);
  r = vfprintf(stream_real(f), fmt, ap);
  va_end(ap);
  return r;
}

int jsr_bionic_puts(const char *s) { return puts(s); }

/* ================================ memory ================================== */

void *jsr_bionic_malloc(size_t n) { return malloc(n); }

void jsr_bionic_free(void *p) { free(p); }

void *jsr_bionic_realloc(void *p, size_t n) { return realloc(p, n); }

void *jsr_bionic_calloc(size_t n, size_t s) { return calloc(n, s); }

/* The engine's CApplication::MapDCMemory maps /dev/zero at exactly
 * 0x20000000..0x21000000.  jsr_memory.c arranges for that range to be free
 * (allow_engine_arena), then this maps it MAP_FIXED so the engine's arena and
 * the pointers it derives from it are exact. */
void *jsr_bionic_mmap(void *addr, size_t len, int prot, int flags, int fd, long off) {
  void *p;
  int arena = ((uintptr_t)addr == (uintptr_t)JSR_ARENA_ADDR && len == (size_t)JSR_ARENA_SIZE);

  if (arena)
    jsr_memory_allow_engine_arena();

  p = mmap(addr, len, prot, arena ? (flags | MAP_FIXED) : flags, fd, (off_t)off);
  if (arena) {
    if (p == MAP_FAILED) {
      jsr_log("[mmap] fixed arena 0x%08lx+0x%08lx failed: %s", (unsigned long)JSR_ARENA_ADDR,
              (unsigned long)JSR_ARENA_SIZE, strerror(errno));
    } else if (p != addr) {
      jsr_log("[mmap] fixed arena came back at %p, not 0x%08lx", p,
              (unsigned long)JSR_ARENA_ADDR);
    }
  }
  return p;
}

int jsr_bionic_munmap(void *addr, size_t len) { return munmap(addr, len); }

/* ============================== pthread ABI =============================== */

/* bionic's pthread_mutex_t is one 32-bit word; we store a heap glibc mutex
 * there.  A zero word is lazily initialised on first lock, as is bionic's
 * static-initialiser encoding (0x4000 recursive, 0x8000 error-check). */
static pthread_mutex_t g_mutex_create_lock = PTHREAD_MUTEX_INITIALIZER;

static int is_bionic_mutex_word(uintptr_t v) { return v < 0x10000u; }

static pthread_mutex_t *mutex_slot(void **m) {
  uintptr_t v;
  pthread_mutex_t *real;

  if (!m)
    return NULL;
  v = (uintptr_t)*m;
  if (!is_bionic_mutex_word(v))
    return (pthread_mutex_t *)v;

  pthread_mutex_lock(&g_mutex_create_lock);
  v = (uintptr_t)*m;
  if (!is_bionic_mutex_word(v)) {
    pthread_mutex_unlock(&g_mutex_create_lock);
    return (pthread_mutex_t *)v;
  }
  real = calloc(1, sizeof *real);
  if (real) {
    if (v == 0x4000) {
      pthread_mutexattr_t a;
      pthread_mutexattr_init(&a);
      pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
      pthread_mutex_init(real, &a);
      pthread_mutexattr_destroy(&a);
    } else if (v == 0x8000) {
      pthread_mutexattr_t a;
      pthread_mutexattr_init(&a);
      pthread_mutexattr_settype(&a, PTHREAD_MUTEX_ERRORCHECK);
      pthread_mutex_init(real, &a);
      pthread_mutexattr_destroy(&a);
    } else {
      pthread_mutex_init(real, NULL);
    }
    *m = real;
  }
  pthread_mutex_unlock(&g_mutex_create_lock);
  return real;
}

int jsr_pthread_mutex_init(void **m, const void *attr) {
  pthread_mutex_t *real;
  int type = 0;

  if (!m)
    return EINVAL;
  (void)attr;
  if (attr)
    type = (int)(*(const uint32_t *)attr);
  /* Re-initialising an already-initialised mutex is undefined in bionic too;
   * replace the old object rather than leak it. */
  if (!is_bionic_mutex_word((uintptr_t)*m)) {
    pthread_mutex_destroy((pthread_mutex_t *)*m);
    free(*m);
    *m = NULL;
  }
  real = calloc(1, sizeof *real);
  if (!real)
    return ENOMEM;
  if (type == 1) { /* bionic PTHREAD_MUTEX_RECURSIVE */
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(real, &a);
    pthread_mutexattr_destroy(&a);
  } else {
    pthread_mutex_init(real, NULL);
  }
  *m = real;
  return 0;
}

int jsr_pthread_mutex_destroy(void **m) {
  uintptr_t v;

  if (!m)
    return 0;
  v = (uintptr_t)*m;
  if (!is_bionic_mutex_word(v)) {
    pthread_mutex_destroy((pthread_mutex_t *)v);
    free((void *)v);
  }
  *m = NULL;
  return 0;
}

int jsr_pthread_mutex_lock(void **m) {
  pthread_mutex_t *real = mutex_slot(m);
  if (!real)
    return EINVAL;
  return pthread_mutex_lock(real);
}

int jsr_pthread_mutex_unlock(void **m) {
  uintptr_t v;

  if (!m)
    return EINVAL;
  v = (uintptr_t)*m;
  if (is_bionic_mutex_word(v))
    return 0; /* not locked: nothing to release */
  return pthread_mutex_unlock((pthread_mutex_t *)v);
}

typedef struct {
  void *(*fn)(void *);
  void *arg;
} jsr_thread_start;

static void *jsr_thread_entry(void *p) {
  jsr_thread_start t = *(jsr_thread_start *)p;
  free(p);
  return t.fn(t.arg);
}

int jsr_pthread_create(unsigned *tid, const void *attr, void *(*fn)(void *), void *arg) {
  jsr_thread_start *t;
  pthread_attr_t a;
  pthread_t pt;
  int r;

  (void)attr;
  if (tid)
    *tid = 0;
  /* The engine's thread helper returns success when it has no start routine. */
  if (!fn)
    return 0;

  t = malloc(sizeof *t);
  if (!t)
    return ENOMEM;
  t->fn = fn;
  t->arg = arg;

  pthread_attr_init(&a);
  pthread_attr_setstacksize(&a, 1024u * 1024u);
  if (attr && ((*(const uint32_t *)attr) & 1u))
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
  r = pthread_create(&pt, &a, jsr_thread_entry, t);
  pthread_attr_destroy(&a);
  if (r != 0) {
    free(t);
    return r;
  }
  if (tid)
    *tid = (unsigned)(uintptr_t)pt;
  return 0;
}

void jsr_pthread_exit(void *ret) {
  pthread_exit(ret);
  __builtin_unreachable();
}

/* bionic and glibc agree that pthread_key_t is one 32-bit word. */
_Static_assert(sizeof(pthread_key_t) == sizeof(unsigned), "pthread_key_t is 32 bits");

int jsr_pthread_key_create(unsigned *key, void (*dtor)(void *)) {
  if (!key)
    return EINVAL;
  return pthread_key_create((pthread_key_t *)key, dtor);
}

int jsr_pthread_key_delete(unsigned key) { return pthread_key_delete((pthread_key_t)key); }

void *jsr_pthread_getspecific(unsigned key) {
  return pthread_getspecific((pthread_key_t)key);
}

int jsr_pthread_setspecific(unsigned key, const void *v) {
  return pthread_setspecific((pthread_key_t)key, v);
}

/* ============================ C++/bionic odds ============================= */

/* libc++'s guard object: byte 0 is "initialised". */
int jsr_cxa_guard_acquire(long *g) {
  unsigned char expected = 0;
  if (!g)
    return 0;
  return __atomic_compare_exchange_n((unsigned char *)g, &expected, 1, 0,
                                     __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

void jsr_cxa_guard_release(long *g) {
  if (g)
    __atomic_store_n((unsigned char *)g, 1, __ATOMIC_RELEASE);
}

void jsr_cxa_guard_abort(long *g) {
  if (g)
    __atomic_store_n((unsigned char *)g, 0, __ATOMIC_RELEASE);
}

void jsr_cxa_pure_virtual(void) {
  jsr_log("[cxx] pure virtual function called");
  abort();
}

void *jsr_operator_new(unsigned size) { return malloc(size ? size : 1); }

void *jsr_operator_new_array(unsigned size) { return malloc(size ? size : 1); }

void jsr_operator_delete(void *p) { free(p); }

void jsr_operator_delete_array(void *p) { free(p); }

int jsr_stack_chk_guard = 0x42424242;

void jsr_stack_chk_fail(void) {
  jsr_log("[cxx] __stack_chk_fail: stack canary corrupted");
  abort();
}

void *jsr_unwind_find_exidx(void *pc, int *count) {
  (void)pc;
  if (count)
    *count = 0;
  return NULL;
}

int jsr_aeabi_atexit(void (*fn)(void *), void *arg, void *dso) {
  return __cxa_atexit(fn, arg, dso);
}

int jsr_android_log_print(int prio, const char *tag, const char *fmt, ...) {
  static const char level[] = {'?', '?', 'V', 'D', 'I', 'W', 'E', 'F', 'S'};
  char lv = (prio >= 0 && prio <= 8) ? level[prio] : '?';
  va_list ap;

  va_start(ap, fmt);
  fprintf(stderr, "[%c/%s] ", lv, tag ? tag : "-");
  vfprintf(stderr, fmt ? fmt : "(null)", ap);
  fputc('\n', stderr);
  fflush(stderr);
  va_end(ap);
  return 1;
}

int jsr_bionic_abort(void) {
  jsr_log("[abort] the engine called abort()");
  abort();
  __builtin_unreachable();
}

int jsr_bionic_raise(int sig) {
  static int logged;
  if (logged++ < 8)
    jsr_log("[signal] the engine raised signal %d", sig);
  return raise(sig);
}

/* =========================== string / bytes =============================== */

void *jsr_bionic_memset(void *d, int c, size_t n) { return memset(d, c, n); }

void *jsr_bionic_memcpy(void *d, const void *s, size_t n) { return memcpy(d, s, n); }

void *jsr_bionic_memmove(void *d, const void *s, size_t n) { return memmove(d, s, n); }

int jsr_bionic_memcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n); }

void *jsr_bionic_memchr(const void *p, int c, size_t n) { return memchr(p, c, n); }

char *jsr_bionic_strcat(char *d, const char *s) { return strcat(d, s); }

char *jsr_bionic_strchr(const char *s, int c) { return strchr(s, c); }

int jsr_bionic_strcmp(const char *a, const char *b) { return strcmp(a, b); }

char *jsr_bionic_strcpy(char *d, const char *s) { return strcpy(d, s); }

size_t jsr_bionic_strlen(const char *s) { return strlen(s); }

int jsr_bionic_strncmp(const char *a, const char *b, size_t n) { return strncmp(a, b, n); }

char *jsr_bionic_strrchr(const char *s, int c) { return strrchr(s, c); }

int jsr_bionic_strcasecmp(const char *a, const char *b) { return strcasecmp(a, b); }

char *jsr_bionic_strerror(int err) { return strerror(err); }

int jsr_bionic_toupper(int c) {
  if (c == EOF)
    return EOF;
  return toupper((unsigned char)c);
}

/* ================================ time ==================================== */

int jsr_bionic_clock_gettime(int clk, void *ts) {
  struct timespec t;
  jsr_b_timespec *b = ts;

  if (!b) {
    errno = EINVAL;
    return -1;
  }
  /* bionic's 32-bit clock ids are the Linux ARM ids on glibc too. */
  if (clock_gettime((clockid_t)clk, &t) != 0)
    return -1;
  b->tv_sec = (int32_t)t.tv_sec;
  b->tv_nsec = (int32_t)t.tv_nsec;
  return 0;
}

long jsr_bionic_time(long *t) {
  time_t now = time(NULL);
  if (t)
    *t = (long)now;
  return (long)now;
}

void *jsr_bionic_gmtime(const long *t) {
  /* glibc's struct tm (9 ints, tm_gmtoff, tm_zone) is bionic's 44-byte shape. */
  _Static_assert(sizeof(struct tm) == 44, "struct tm layout matches bionic");
  time_t v = t ? (time_t)*t : time(NULL);
  return gmtime(&v);
}

void *jsr_bionic_localtime(const long *t) {
  time_t v = t ? (time_t)*t : time(NULL);
  return localtime(&v);
}

unsigned jsr_bionic_sleep(unsigned seconds) { return (unsigned)sleep(seconds); }

long jsr_bionic_lrand48(void) { return lrand48(); }

void jsr_bionic_srand48(long seed) { srand48(seed); }

void jsr_bionic_qsort(void *base, size_t n, size_t size,
                      int (*cmp)(const void *, const void *)) {
  qsort(base, n, size, cmp);
}

/* ================================ init ==================================== */

void jsr_bionic_init(void) {
  jsr_stderr_fake = stderr;
  jsr_log("[bionic] init: data path %s; stream shims installed",
          g_data_path[0] ? g_data_path : "(unset)");
}
