/* a30.h -- shared interface for the Jet Set Radio Miyoo A30 host.
 *
 * The host is a normal 32-bit ARM hard-float Linux program. The game's
 * armeabi-v7a libjetsetradio.so is soft-float and is loaded by so_util.c.
 * Only the engine<->host boundaries that pass float/double need thunks.
 */
#ifndef JSR_A30_H
#define JSR_A30_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <SDL2/SDL.h>

#include "jni.h"
#include "so_util.h"

#define JSR_PACKAGE "com.sega.jetsetradio"
#define JSR_CLS_LIB "com/sega/jetsetradio/JetsetradioLib"

/* The A30 panel is physically 480x640; the game renders 640x480. */
#define JSR_GAME_W 640
#define JSR_GAME_H 480
#define JSR_PANEL_W 480
#define JSR_PANEL_H 640

/* The engine's fixed /dev/zero arena (CApplication::MapDCMemory). */
#define JSR_ARENA_ADDR 0x20000000u
#define JSR_ARENA_SIZE 0x01000000u

typedef struct JsrNative {
  void (*init)(void *env, void *cls, int width, int height, int language);
  void (*step)(void *env, void *cls);
  void (*exit)(void *env, void *cls);
  void (*onPause)(void *env, void *cls);
  void (*onResume)(void *env, void *cls);
  void (*backPressed)(void *env, void *cls);
  void (*startSendingTouches)(void *env, void *cls);
  void (*sendTouch)(void *env, void *cls, int action, int id, float x, float y,
                    float pressure, float size);
  void (*endSendingTouches)(void *env, void *cls);
  void (*finalTextureRender)(void *env, void *cls, int which);
  jint (*audioFillStreamBuffer)(void *env, void *cls, jint stream, void *buf, jint samples);
  jint (*isSaving)(void *env, void *cls);
  jint (*isLocked30Fps)(void *env, void *cls);
  jint (*getGraffitiWidth)(void *env, void *cls);
  jint (*getGraffitiHeight)(void *env, void *cls);
  void *(*getGraffitiImage)(void *env, void *cls, int w, int h, void *bb);
  void *(*getSubtitle)(void *env, void *cls, int which);
  void (*updateInput)(void *env, void *cls, int changed, int left, int right,
                      int up, int down, int jump, int back, int graffiti,
                      int dash, int pause, int left_x, int left_y,
                      int right_x, int right_y);
  void (*setHardwareLevel)(void *env, void *cls, int level);
  jint (*licenseID)(void *env, void *cls);
  void (*videoEnd)(void *env, void *cls);
} JsrNative;

extern JsrNative g_nat;
extern so_module g_mod;
extern char g_data_path[512];
extern void *g_lib_cls;
extern JObj *g_lib_obj;
extern int g_jsr_inited;
extern volatile int g_running;
extern volatile int g_exit_requested;
extern SDL_Window *g_window;
extern SDL_GLContext g_gl_ctx;

/* log.c */
void jsr_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void jsr_log_set_quiet(int quiet);
void jsr_log_flush(void);
void jsr_fatal(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));

/* config.c: a tiny config.ini plus environment overrides. */
int jsr_config_bool(const char *section, const char *key, int def);
int jsr_config_int(const char *section, const char *key, int def);
float jsr_config_float(const char *section, const char *key, float def);
const char *jsr_config_text(const char *section, const char *key, const char *def);
int jsr_config_load(const char *root);

/* bionic_a30.c */
const char *jsr_data_base(void);
const char *jsr_translate_path(const char *path, char *out, size_t cap);
void jsr_bionic_init(void);
int jsr_bionic_stat(const char *path, void *out);
void *jsr_bionic_opendir(const char *path);
void *jsr_bionic_readdir(void *dir);
int jsr_bionic_closedir(void *dir);
int jsr_bionic_open(const char *path, int flags, ...);
int jsr_bionic_close(int fd);
FILE *jsr_bionic_fopen(const char *path, const char *mode);
int jsr_bionic_mkdir(const char *path, unsigned mode);
int jsr_bionic_remove(const char *path);
void *jsr_bionic_mmap(void *addr, size_t len, int prot, int flags, int fd, long off);
int jsr_bionic_munmap(void *addr, size_t len);
void *jsr_bionic_malloc(size_t n);
void jsr_bionic_free(void *p);
void *jsr_bionic_realloc(void *p, size_t n);
void *jsr_bionic_calloc(size_t n, size_t s);
int jsr_bionic_fflush(FILE *f);
int jsr_bionic_fclose(FILE *f);
size_t jsr_bionic_fread(void *p, size_t s, size_t n, FILE *f);
size_t jsr_bionic_fwrite(const void *p, size_t s, size_t n, FILE *f);
int jsr_bionic_fseek(FILE *f, long off, int whence);
long jsr_bionic_ftell(FILE *f);
int jsr_bionic_fputc(int c, FILE *f);
int jsr_bionic_fputs(const char *s, FILE *f);
int jsr_bionic_fprintf(FILE *f, const char *fmt, ...);
int jsr_bionic_puts(const char *s);
int jsr_bionic_abort(void);
int jsr_bionic_raise(int sig);
void *jsr_bionic_memset(void *d, int c, size_t n);
void *jsr_bionic_memcpy(void *d, const void *s, size_t n);
void *jsr_bionic_memmove(void *d, const void *s, size_t n);
int jsr_bionic_memcmp(const void *a, const void *b, size_t n);
void *jsr_bionic_memchr(const void *p, int c, size_t n);
char *jsr_bionic_strcat(char *d, const char *s);
char *jsr_bionic_strchr(const char *s, int c);
int jsr_bionic_strcmp(const char *a, const char *b);
char *jsr_bionic_strcpy(char *d, const char *s);
size_t jsr_bionic_strlen(const char *s);
int jsr_bionic_strncmp(const char *a, const char *b, size_t n);
char *jsr_bionic_strrchr(const char *s, int c);
int jsr_bionic_strcasecmp(const char *a, const char *b);
char *jsr_bionic_strerror(int err);
int jsr_bionic_toupper(int c);
int jsr_bionic_clock_gettime(int clk, void *ts);
long jsr_bionic_time(long *t);
void *jsr_bionic_gmtime(const long *t);
void *jsr_bionic_localtime(const long *t);
unsigned jsr_bionic_sleep(unsigned seconds);
long jsr_bionic_lrand48(void);
void jsr_bionic_srand48(long seed);
void jsr_bionic_qsort(void *base, size_t n, size_t size,
                      int (*cmp)(const void *, const void *));
char *jsr_bionic_getcwd(char *buf, size_t size);
int jsr_bionic_chdir(const char *path);

/* C++/bionic data symbols used by the engine. */
extern char jsr_sf_fake[];
extern FILE *jsr_stderr_fake;
extern int jsr_stack_chk_guard;
int jsr_cxa_guard_acquire(long *g);
void jsr_cxa_guard_release(long *g);
void jsr_cxa_guard_abort(long *g);
void jsr_cxa_pure_virtual(void);
void *jsr_operator_new(unsigned size);
void *jsr_operator_new_array(unsigned size);
void jsr_operator_delete(void *p);
void jsr_operator_delete_array(void *p);
void jsr_stack_chk_fail(void);
void *jsr_unwind_find_exidx(void *pc, int *count);
int jsr_aeabi_atexit(void (*fn)(void *), void *arg, void *dso);
int jsr_android_log_print(int prio, const char *tag, const char *fmt, ...);

/* bionic pthread/setjmp */
typedef struct { void *p; } jsr_mutex_slot;
int jsr_pthread_mutex_init(void **m, const void *attr);
int jsr_pthread_mutex_destroy(void **m);
int jsr_pthread_mutex_lock(void **m);
int jsr_pthread_mutex_unlock(void **m);
int jsr_pthread_create(unsigned *tid, const void *attr, void *(*fn)(void *), void *arg);
void jsr_pthread_exit(void *ret) __attribute__((noreturn));
int jsr_pthread_key_create(unsigned *key, void (*dtor)(void *));
int jsr_pthread_key_delete(unsigned key);
void *jsr_pthread_getspecific(unsigned key);
int jsr_pthread_setspecific(unsigned key, const void *v);
int jsr_b_setjmp(void *env);
void jsr_b_longjmp(void *env, int value) __attribute__((noreturn));
int jsr_b_sigsetjmp(void *env, int savemask);
void jsr_b_siglongjmp(void *env, int value) __attribute__((noreturn));

/* abi thunks for libm and GL */
float jsr_acosf(float x);
float jsr_asinf(float x);
float jsr_atan2f(float y, float x);
float jsr_ceilf(float x);
float jsr_cosf(float x);
float jsr_floorf(float x);
float jsr_logf(float x);
float jsr_powf(float x, float y);
float jsr_sinf(float x);
float jsr_sqrtf(float x);
double jsr_acos(double x);
double jsr_atan2(double y, double x);
double jsr_ceil(double x);
double jsr_cos(double x);
double jsr_modf(double x, double *ip);
double jsr_pow(double x, double y);
double jsr_sin(double x);
double jsr_sqrt(double x);
double jsr_strtod(const char *s, char **end);

/* gl_thunks.c */
void jsr_gl_init(void);
void jsr_gl_bind_framebuffer(unsigned target, unsigned fbo);

/* jsr_memory.c */
int jsr_memory_prepare(void);
void jsr_memory_allow_engine_arena(void);

/* jsr_gl.c */
int jsr_egl_ensure(void);
void jsr_egl_swap(void);

/* jsr_input.c */
int jsr_input_install(so_module *module);
void jsr_input_init(void);
void jsr_input_poll(void);
int jsr_input_pad_connected(void);
void jsr_input_shutdown(void);

/* jsr_audio.c */
int jsr_audio_start(void);
void jsr_audio_bind(so_module *module);
void jsr_audio_stop(void);
void jsr_audio_pause(int paused);

/* jsr_java.c */
void jsr_java_patch_monitors(void);
int jsr_java_answer_play_video(void);

/* jsr_menu.c */
int jsr_menu_remove_more_games(so_module *module);

/* jsr_icon.c */
int jsr_icon_ensure(const char *dir);


/* a30_present.c */
int a30_present_init(SDL_Window *window);
void a30_present_frame(void);
void a30_present_bind_framebuffer(unsigned target, unsigned fbo);
void a30_present_shutdown(void);
void a30_present_panel_size(int *w, int *h);

/* imports */
extern const so_default_dynlib a30_imports[];
extern const int a30_imports_count;

#endif
