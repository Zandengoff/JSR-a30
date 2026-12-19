/* main.c -- Jet Set Radio on the Miyoo A30.
 *
 * Loads the user's Android libjetsetradio.so into this hard-float Linux
 * process, supplies the bionic/JNI/GL boundary, creates the SDL/EGL window
 * and runs the engine at a locked 30 Hz into a rotated offscreen present.
 */
#include <errno.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <limits.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <SDL2/SDL.h>
#include <GLES2/gl2.h>

#include "a30.h"

/* gl_thunks.c */
extern int a30_loading_skip;
#include "jsr_render_safety.h"
#include "so_util.h"

so_module g_mod;
char g_data_path[512] = ".";
volatile int g_running;
volatile int g_exit_requested;
SDL_Window *g_window;
SDL_GLContext g_gl_ctx;

/* jsr_java.c provides the strong one; this keeps load-only builds linking. */
__attribute__((weak)) int jsr_java_answer_play_video(void) { return 0; }

typedef struct {
  volatile unsigned seq;
  volatile float fps;
  volatile float ms;
  volatile unsigned frames;
  volatile float min_fps;
  volatile float max_fps;
  volatile unsigned area;
  volatile unsigned hz;
} JsrFpsState;

static JsrFpsState g_fps;

/* FPS is diagnostic state, not a log: publish it to tmpfs (/dev/shm, or /tmp
 * if /dev/shm is absent). Nothing here touches the SD card or debug log. */
static void fps_status_write(void) {
  char buf[192];
  int n = snprintf(buf, sizeof buf,
                   "fps=%.1f\nms=%.1f\nframes=%u\nmin=%.1f\nmax=%.1f\narea=%u\nhz=%u\nseq=%u\n",
                   (double)g_fps.fps, (double)g_fps.ms, g_fps.frames,
                   (double)g_fps.min_fps, (double)g_fps.max_fps, g_fps.area, g_fps.hz, g_fps.seq);
  if (n <= 0)
    return;
  const char *paths[] = {"/dev/shm/jsr_fps", "/tmp/jsr_fps"};
  for (unsigned i = 0; i < sizeof paths / sizeof paths[0]; i++) {
    int fd = open(paths[i], O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
      (void)write(fd, buf, (size_t)n);
      close(fd);
      return;
    }
  }
}

static uint64_t now_ns(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static void sleep_ns(uint64_t ns) {
  struct timespec ts = {(time_t)(ns / 1000000000ull), (long)(ns % 1000000000ull)};
  while (nanosleep(&ts, &ts) < 0 && errno == EINTR) {}
}

static void set_data_path(void) {
  const char *env = getenv("JSR_DIR");
  if (!env || !*env)
    env = getenv("JSR_A30_DIR");
  if (!env || !*env)
    env = ".";
  char resolved[PATH_MAX];
  const char *use = realpath(env, resolved) ? resolved : env;
  size_t n = strlen(use);
  if (n >= sizeof g_data_path)
    n = sizeof g_data_path - 1;
  memcpy(g_data_path, use, n);
  g_data_path[n] = 0;
  jsr_log("[boot] game folder: %s", g_data_path);
}

static void fatal_signal(int sig) {
  jsr_log("[fatal] signal %d in pid %d", sig, (int)getpid());
  jsr_log_flush();
  _exit(128 + sig);
}

static void install_signals(void) {
  struct sigaction sa;
  memset(&sa, 0, sizeof sa);
  sa.sa_handler = fatal_signal;
  sigemptyset(&sa.sa_mask);
  sigaction(SIGSEGV, &sa, NULL);
  sigaction(SIGABRT, &sa, NULL);
  sigaction(SIGILL, &sa, NULL);
  sigaction(SIGBUS, &sa, NULL);
}

static void find_natives(void) {
#define NAT(field, sym, required)                                                         \
  do {                                                                                    \
    g_nat.field = (void *)so_try_find_addr_rx(&g_mod, "Java_com_sega_jetsetradio_JetsetradioLib_" sym); \
    jsr_log("[boot] %-24s %s", sym, g_nat.field ? "found" : "MISSING");                   \
    if ((required) && !g_nat.field)                                                       \
      jsr_fatal("the game library has no " sym);                                           \
  } while (0)
  NAT(init, "init", 1);
  NAT(step, "step", 1);
  NAT(exit, "exit", 0);
  NAT(onPause, "onPause", 0);
  NAT(onResume, "onResume", 0);
  NAT(backPressed, "backPressed", 0);
  NAT(startSendingTouches, "startSendingTouches", 0);
  NAT(sendTouch, "sendTouch", 0);
  NAT(endSendingTouches, "endSendingTouches", 0);
  NAT(finalTextureRender, "finalTextureRender", 0);
  NAT(audioFillStreamBuffer, "audioFillStreamBuffer", 1);
  NAT(isSaving, "isSaving", 0);
  NAT(isLocked30Fps, "isLocked30Fps", 0);
  NAT(getGraffitiWidth, "getGraffitiWidth", 0);
  NAT(getGraffitiHeight, "getGraffitiHeight", 0);
  NAT(getGraffitiImage, "getGraffitiImage", 0);
  NAT(getSubtitle, "getSubtitle", 0);
  NAT(updateInput, "updateInput", 1);
  NAT(setHardwareLevel, "setHardwareLevel", 0);
  NAT(licenseID, "licenseID", 0);
  NAT(videoEnd, "videoEnd", 0);
#undef NAT
}

static int load_game(int patch) {
  char path[768];
  const char *lib = getenv("JSR_LIBRARY");
  if (!lib || !*lib)
    lib = "libjetsetradio.so";
  snprintf(path, sizeof path, "%s/%s", g_data_path, lib);

  jsr_log("[boot] loading %s", path);
  if (so_load(&g_mod, path) < 0)
    return -1;
  so_relocate(&g_mod);
  int left = so_resolve(&g_mod, (so_default_dynlib *)a30_imports,
                        a30_imports_count * (int)sizeof(so_default_dynlib), 0);
  jsr_log("[boot] imported symbols left unresolved: %d", left);
  if (left)
    jsr_log("[boot] WARNING: unresolved imports; check imports_a30.c");
  if (patch) {
    if (!jsr_input_install(&g_mod))
      jsr_log("[input] controller hook profile not applied");
    if (!jsr_render_safety_install(&g_mod))
      jsr_log("[shadow] render-safety profile not applied");
    if (!jsr_menu_remove_more_games(&g_mod))
      jsr_log("[menu] More Games patch profile not applied");
  }
  so_flush_caches(&g_mod);
  jsr_audio_bind(&g_mod);
  find_natives();
  so_finalize(&g_mod);
  return 0;
}

static int create_window(void) {
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) < 0)
    jsr_fatal("SDL_Init: %s", SDL_GetError());
  if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0)
    jsr_log("[audio] SDL audio init failed: %s", SDL_GetError());

  SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, "1");
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
  SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

  int w = JSR_PANEL_W, h = JSR_PANEL_H;
  a30_present_panel_size(&w, &h);
  g_window = SDL_CreateWindow("Jet Set Radio", SDL_WINDOWPOS_UNDEFINED,
                              SDL_WINDOWPOS_UNDEFINED, w, h,
                              SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN_DESKTOP);
  if (!g_window)
    g_window = SDL_CreateWindow("Jet Set Radio", SDL_WINDOWPOS_UNDEFINED,
                                SDL_WINDOWPOS_UNDEFINED, w, h,
                                SDL_WINDOW_OPENGL);
  if (!g_window)
    jsr_fatal("SDL_CreateWindow: %s", SDL_GetError());

  g_gl_ctx = SDL_GL_CreateContext(g_window);
  if (!g_gl_ctx)
    jsr_fatal("SDL_GL_CreateContext: %s", SDL_GetError());
  SDL_GL_MakeCurrent(g_window, g_gl_ctx);
  SDL_GL_SetSwapInterval(0);
  jsr_log("[gl] GL_VERSION=%s GL_RENDERER=%s",
          (const char *)glGetString(GL_VERSION),
          (const char *)glGetString(GL_RENDERER));
  if (!a30_present_init(g_window))
    jsr_fatal("the offscreen present FBO could not be created; see the log");
  return 0;
}

static void run_jni(void) {
  jni_init();
  jsr_java_patch_monitors();
  g_lib_obj = jni_new(JSR_CLS_LIB);
  g_lib_cls = jni_class(JSR_CLS_LIB)->obj;
  jsr_log("[boot] JetsetradioLib class=%p object=%p", g_lib_cls, (void *)g_lib_obj);

  void (*init_ids)(void *, void *, void *) =
      (void *)so_try_find_addr_rx(&g_mod, "Java_com_sega_jetsetradio_JetsetradioLib_initIDs");
  if (init_ids)
    init_ids(g_jni_env, g_lib_obj, g_lib_obj);
  else
    jsr_log("[boot] initIDs missing");

  jint (*on_load)(void *, void *) =
      (void *)so_try_find_addr_rx(&g_mod, "JNI_OnLoad");
  if (on_load)
    jsr_log("[boot] JNI_OnLoad -> 0x%x", (unsigned)on_load(g_jni_vm, NULL));
}

static void run_game(void) {
  jsr_input_init();
  if (!jsr_egl_ensure())
    jsr_fatal("no GLES2 context");

  g_nat.init(g_jni_env, g_lib_cls, JSR_GAME_W, JSR_GAME_H, 0);
  g_jsr_inited = 1;

  if (g_nat.setHardwareLevel)
    g_nat.setHardwareLevel(g_jni_env, g_lib_cls, 1);
  jsr_log("[boot] engine up %dx%d; locked30=%d", JSR_GAME_W, JSR_GAME_H,
          g_nat.isLocked30Fps ? g_nat.isLocked30Fps(g_jni_env, g_lib_cls) : -1);

  jsr_audio_start();
  g_running = 1;
  uint32_t *stage_area = (uint32_t *)so_try_find_addr_rx(&g_mod, "u32StageArea");
  static float *lod_object_g;
  static float *lod_value_g;
  static float lod_force;
  {
    float *lod_object = (float *)so_try_find_addr_rx(&g_mod, "fStageObjectMipDistance");
    float *lod_value = (float *)so_try_find_addr_rx(&g_mod, "fStageMipValue");
    float *mip_const = (float *)((uintptr_t)g_mod.load_virtbase + 0x28f1f8u);
    uintptr_t base = (uintptr_t)g_mod.load_virtbase;
    const char *draw = getenv("JSR_DRAW_DIST");
    const char *want = getenv("JSR_LOD_DIST");
    float draw_d = draw && *draw ? (float)atof(draw) : 0.0f;
    float lod_d = want && *want ? (float)atof(want) : 0.0f;

    if (draw_d > 0.0f) {
      uintptr_t slots[] = {0x2b8920u, 0x2b8924u, 0x2b8928u, 0x2b892cu,
                           0x2b8930u, 0x2b15c8u, 0x2b15ccu, 0x2b15d0u,
                           0x2b15d4u};
      for (unsigned i = 0; i < sizeof slots / sizeof slots[0]; i++)
        *(float *)(base + slots[i]) = draw_d;
    }

    if (lod_d > 0.0f) {
      uintptr_t startp = (uintptr_t)mip_const;
      uintptr_t page = startp & ~(uintptr_t)0xfffu;
      size_t span = (startp + 0xB8u) - page;
      span = (span + 0xfffu) & ~(size_t)0xfffu;
      if (mprotect((void *)page, span,
                   PROT_READ | PROT_WRITE | PROT_EXEC) == 0)
        for (int e = 0; e < 46; e++)
          mip_const[e] = lod_d * lod_d;

      float *scales[2] = {(float *)(base + 0x177a78u),
                          (float *)(base + 0x17cf28u)};
      for (int si = 0; si < 2; si++) {
        uintptr_t sp = (uintptr_t)scales[si] & ~(uintptr_t)0xfffu;
        if (mprotect((void *)sp, 0x1000,
                     PROT_READ | PROT_WRITE | PROT_EXEC) == 0)
          *scales[si] = lod_d * lod_d;
      }

      float *clip_far = (float *)(base + 0x28f2b0u);
      uintptr_t cstart = (uintptr_t)clip_far;
      uintptr_t cpage = cstart & ~(uintptr_t)0xfffu;
      size_t cspan = (cstart + 0xB8u) - cpage;
      cspan = (cspan + 0xfffu) & ~(size_t)0xfffu;
      if (mprotect((void *)cpage, cspan,
                   PROT_READ | PROT_WRITE | PROT_EXEC) == 0)
        for (int e = 0; e < 46; e++)
          clip_far[e] = lod_d * lod_d;

      if (lod_object) *lod_object = lod_d;
      if (lod_value) *lod_value = lod_d;
      lod_object_g = lod_object;
      lod_value_g = lod_value;
      lod_force = lod_d;
    }
    jsr_log("[lod] lod=%.0f draw=%.0f", (double)lod_d, (double)draw_d);
  }
  volatile int *shadows_off = (volatile int *)so_try_find_addr_rx(&g_mod, "shadowsDisabled");
  int shadows_force = -1;
  {
    const char *sh = getenv("JSR_SHADOWS");
    if (sh && *sh)
      shadows_force = atoi(sh);
  }
  const char *fps_env = getenv("JSR_FPS");
  int show_fps = !fps_env || strcmp(fps_env, "0") != 0;
  uint64_t fps_t0 = now_ns();
  unsigned fps_n = 0;
  jsr_log("[boot] running");

  uint64_t deadline = now_ns();
  uint64_t remainder = 0;
  while (!g_exit_requested) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT)
        g_exit_requested = 1;
    }
    if (g_exit_requested)
      break;

    /* Every screen (load, title, menus, cutscenes, gameplay) is paced at
     * 30 Hz.  Keep this the only rate control in the port. */
    g_fps.hz = 30;
    remainder += 1000000000ull;
    uint64_t step = remainder / 30u;
    remainder %= 30u;
    deadline += step;
    uint64_t t = now_ns();
    if (t > deadline + 100000000ull)
      deadline = t; /* after a load hitch, do not burst frames */
    if (t < deadline)
      sleep_ns(deadline - t);

    if (lod_force > 0.0f) {
      if (lod_object_g) *lod_object_g = lod_force;
      if (lod_value_g) *lod_value_g = lod_force;
    }
    if (shadows_force >= 0 && shadows_off)
      *shadows_off = shadows_force ? 1 : 0;
    jsr_input_poll();
    g_nat.step(g_jni_env, g_lib_cls);
    jsr_egl_swap();
    if (show_fps) {
      fps_n++;
      uint64_t elapsed = now_ns() - fps_t0;
      if (elapsed >= 2000000000ull) {
        float fps = (float)((double)fps_n * 1e9 / (double)elapsed);
        float ms = (float)((double)elapsed / 1e6 / (fps_n ? fps_n : 1));
        g_fps.fps = fps;
        g_fps.ms = ms;
        g_fps.frames += fps_n;
        if (!g_fps.min_fps || fps < g_fps.min_fps) g_fps.min_fps = fps;
        if (fps > g_fps.max_fps) g_fps.max_fps = fps;
        g_fps.area = stage_area ? *stage_area : 0;
        g_fps.seq++;
        fps_status_write();
        fps_t0 = now_ns();
        fps_n = 0;
      }
    }

    if (jsr_java_answer_play_video()) {
      jsr_log("[video] Heritage playback skipped; ending video state");
      if (g_nat.videoEnd)
        g_nat.videoEnd(g_jni_env, g_lib_cls);
    }
  }

  g_running = 0;
  jsr_audio_stop();
  jsr_input_shutdown();
  if (g_nat.exit)
    g_nat.exit(g_jni_env, g_lib_cls);
}

int main(int argc, char **argv) {
  (void)argc;
  (void)argv;
  set_data_path();
  jsr_icon_ensure(g_data_path);
  jsr_config_load(g_data_path);
  jsr_bionic_init();
  install_signals();

  int load_only = getenv("JSR_LOAD_ONLY") != NULL;
  if (load_only) {
    jsr_log("[boot] LOAD_ONLY mode");
    if (!jsr_memory_prepare())
      jsr_fatal("the game's fixed 0x20000000 arena is unavailable");
    if (load_game(1) < 0)
      jsr_fatal("load failed");
    if (!getenv("JSR_LOAD_ONLY_NOINIT")) {
      jsr_log("[boot] running constructors");
      so_execute_init_array(&g_mod);
    }
    if (getenv("JSR_LOAD_ONLY_JNI")) {
      run_jni();
    }
    if (getenv("JSR_ARENA_TEST")) {
      void (*sy_hw_init)(void) = (void *)so_try_find_addr_rx(&g_mod, "syHwInit");
      jsr_log("[arena] syHwInit=%p", (void *)sy_hw_init);
      if (sy_hw_init)
        sy_hw_init();
      volatile unsigned char *p = (volatile unsigned char *)JSR_ARENA_ADDR;
      p[0] = 0x5a;
      jsr_log("[arena] mapped byte at 0x20000000 = 0x%02x", p[0]);
    }
    jsr_log("[boot] LOAD_ONLY OK");
    jsr_log_flush();
    _exit(0);
  }

  if (!jsr_memory_prepare())
    jsr_fatal("the game's fixed 0x20000000 arena is unavailable");
  if (load_game(1) < 0)
    jsr_fatal("could not load libjetsetradio.so; is the APK data installed?");
  create_window();
  so_execute_init_array(&g_mod);
  run_jni();
  run_game();

  a30_present_shutdown();
  SDL_GL_DeleteContext(g_gl_ctx);
  SDL_DestroyWindow(g_window);
  SDL_Quit();
  jsr_log_flush();
  _exit(0);
}
