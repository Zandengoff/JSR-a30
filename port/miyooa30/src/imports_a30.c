/* imports_a30.c -- the import table for libjetsetradio.so.
 *
 * libjetsetradio.so is a bionic armeabi-v7a soft-float library.  This file
 * names one host function (or object) for every symbol the .so leaves
 * undefined, so so_resolve() can bind its PLT/GOT slots.  The table must
 * match the .so's UND set exactly: an entry whose name is absent is dead
 * weight, and a missing entry leaves a NULL call at run time.
 *
 * Sources of each binding:
 *   - jsr_bionic_* / jsr_pthread_* / jsr_b_*  bionic ABI shims (bionic_a30.c,
 *     bionic_setjmp.S) declared in a30.h.
 *   - jsr_* libm and GL wrappers               soft-float bridges (gl_thunks.c).
 *   - jsr_operator_* / jsr_cxa_*               C++ ABI, declared in a30.h.
 *   - direct glibc/libm/zlib/GLES2 symbols     where the two ABIs agree; the
 *     Makefile links these (-lGLESv2 -lz -lm).
 *
 * The game's weak imports (_Jv_RegisterClasses and the frame-registration
 * hooks) are bound to a stub that returns 0.  A table entry with func == 0
 * is treated as "not found" by so_resolve(), so a stub is used instead.
 */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include <zlib.h>

#include <GLES2/gl2.h>

#include "a30.h"
#include "gl_thunks.h"

/* The ABI-mandated termination hook.  glibc declares it in <stdlib.h>; the
 * local declaration keeps this file independent of feature-test macros. */
extern void __cxa_finalize(void *dso);

/* Weak imports have no implementation and are never called; a function
 * returning 0 is all the loader needs to make the relocation non-null. */
static int jsr_weak_stub(void) { return 0; }

#define IMP(sym, fn) { sym, (uintptr_t)(fn) }

const so_default_dynlib a30_imports[] = {
    /* ── C++ ABI / runtime support ─────────────────────────────────────── */
    IMP("_ZdaPv", jsr_operator_delete_array),
    IMP("_ZdlPv", jsr_operator_delete),
    IMP("_Znaj", jsr_operator_new_array),
    IMP("_Znwj", jsr_operator_new),
    IMP("__aeabi_atexit", jsr_aeabi_atexit),
    IMP("__cxa_finalize", __cxa_finalize),
    IMP("__cxa_guard_abort", jsr_cxa_guard_abort),
    IMP("__cxa_guard_acquire", jsr_cxa_guard_acquire),
    IMP("__cxa_guard_release", jsr_cxa_guard_release),
    IMP("__cxa_pure_virtual", jsr_cxa_pure_virtual),
    IMP("__deregister_frame_info", jsr_weak_stub),
    IMP("__gnu_Unwind_Find_exidx", jsr_unwind_find_exidx),
    IMP("__register_frame_info", jsr_weak_stub),
    IMP("_Jv_RegisterClasses", jsr_weak_stub),

    /* ── errno / stack protector / stdio data ──────────────────────────── */
    IMP("__errno", __errno_location),
    IMP("__sF", jsr_sf_fake),
    IMP("__stack_chk_fail", jsr_stack_chk_fail),
    IMP("__stack_chk_guard", &jsr_stack_chk_guard),

    /* ── C library, serviceable through the bionic shims ───────────────── */
    IMP("abort", jsr_bionic_abort),
    IMP("calloc", jsr_bionic_calloc),
    IMP("clock_gettime", jsr_bionic_clock_gettime),
    IMP("close", jsr_bionic_close),
    IMP("closedir", jsr_bionic_closedir),
    IMP("fclose", jsr_bionic_fclose),
    IMP("fflush", jsr_bionic_fflush),
    IMP("fopen", jsr_bionic_fopen),
    IMP("fprintf", jsr_bionic_fprintf),
    IMP("fputc", jsr_bionic_fputc),
    IMP("fputs", jsr_bionic_fputs),
    IMP("fread", jsr_bionic_fread),
    IMP("free", jsr_bionic_free),
    IMP("fseek", jsr_bionic_fseek),
    IMP("ftell", jsr_bionic_ftell),
    IMP("fwrite", jsr_bionic_fwrite),
    IMP("gmtime", jsr_bionic_gmtime),
    IMP("localtime", jsr_bionic_localtime),
    IMP("lrand48", jsr_bionic_lrand48),
    IMP("malloc", jsr_bionic_malloc),
    IMP("memchr", jsr_bionic_memchr),
    IMP("memcmp", jsr_bionic_memcmp),
    IMP("memcpy", jsr_bionic_memcpy),
    IMP("memmove", jsr_bionic_memmove),
    IMP("memset", jsr_bionic_memset),
    IMP("mkdir", jsr_bionic_mkdir),
    IMP("mmap", jsr_bionic_mmap),
    IMP("munmap", jsr_bionic_munmap),
    IMP("open", jsr_bionic_open),
    IMP("opendir", jsr_bionic_opendir),
    IMP("pthread_create", jsr_pthread_create),
    IMP("pthread_exit", jsr_pthread_exit),
    IMP("pthread_getspecific", jsr_pthread_getspecific),
    IMP("pthread_key_create", jsr_pthread_key_create),
    IMP("pthread_key_delete", jsr_pthread_key_delete),
    IMP("pthread_mutex_destroy", jsr_pthread_mutex_destroy),
    IMP("pthread_mutex_init", jsr_pthread_mutex_init),
    IMP("pthread_mutex_lock", jsr_pthread_mutex_lock),
    IMP("pthread_mutex_unlock", jsr_pthread_mutex_unlock),
    IMP("pthread_setspecific", jsr_pthread_setspecific),
    IMP("puts", jsr_bionic_puts),
    IMP("qsort", jsr_bionic_qsort),
    IMP("raise", jsr_bionic_raise),
    IMP("readdir", jsr_bionic_readdir),
    IMP("realloc", jsr_bionic_realloc),
    IMP("remove", jsr_bionic_remove),
    IMP("sleep", jsr_bionic_sleep),
    IMP("srand48", jsr_bionic_srand48),
    IMP("stat", jsr_bionic_stat),
    IMP("strcasecmp", jsr_bionic_strcasecmp),
    IMP("strcat", jsr_bionic_strcat),
    IMP("strchr", jsr_bionic_strchr),
    IMP("strcmp", jsr_bionic_strcmp),
    IMP("strcpy", jsr_bionic_strcpy),
    IMP("strerror", jsr_bionic_strerror),
    IMP("strlen", jsr_bionic_strlen),
    IMP("strncmp", jsr_bionic_strncmp),
    IMP("strrchr", jsr_bionic_strrchr),
    IMP("time", jsr_bionic_time),
    IMP("toupper", jsr_bionic_toupper),

    /* ── setjmp/longjmp: the bionic-frame versions (softfp d8-d15) ─────── */
    IMP("longjmp", jsr_b_longjmp),
    IMP("setjmp", jsr_b_setjmp),

    /* ── libm: soft-float bridges (see gl_thunks.c) ────────────────────── */
    IMP("acos", jsr_acos),
    IMP("acosf", jsr_acosf),
    IMP("asinf", jsr_asinf),
    IMP("atan2", jsr_atan2),
    IMP("atan2f", jsr_atan2f),
    IMP("ceil", jsr_ceil),
    IMP("ceilf", jsr_ceilf),
    IMP("cos", jsr_cos),
    IMP("cosf", jsr_cosf),
    IMP("floorf", jsr_floorf),
    IMP("logf", jsr_logf),
    IMP("modf", jsr_modf),
    IMP("pow", jsr_pow),
    IMP("powf", jsr_powf),
    IMP("sin", jsr_sin),
    IMP("sinf", jsr_sinf),
    IMP("sqrt", jsr_sqrt),
    IMP("sqrtf", jsr_sqrtf),
    IMP("strtod", jsr_strtod),

    /* ── libc/libm with an ABI identical to the host's ─────────────────── */
    IMP("snprintf", snprintf),
    IMP("sprintf", sprintf),
    IMP("sscanf", sscanf),
    IMP("strtoul", strtoul),
    IMP("vsnprintf", vsnprintf),
    IMP("vsprintf", vsprintf),
    IMP("wcschr", wcschr),
    IMP("wcscpy", wcscpy),
    IMP("wcslen", wcslen),

    /* ── zlib ──────────────────────────────────────────────────────────── */
    IMP("crc32", crc32),
    IMP("deflate", deflate),
    IMP("deflateEnd", deflateEnd),
    IMP("deflateInit2_", deflateInit2_),
    IMP("deflateReset", deflateReset),
    IMP("inflate", inflate),
    IMP("inflateEnd", inflateEnd),
    IMP("inflateInit_", inflateInit_),
    IMP("inflateReset", inflateReset),

    /* ── GLES2: framebuffer redirect + float bridges ───────────────────── */
    IMP("glBindFramebuffer", jsr_gl_bind_framebuffer),
    IMP("glClearColor", jsr_gl_clear_color),
    IMP("glClearDepthf", jsr_gl_clear_depthf),
    IMP("glPolygonOffset", jsr_gl_polygon_offset),
    IMP("glUniform1f", jsr_gl_uniform1f),
    IMP("glUniform2f", jsr_gl_uniform2f),
    IMP("glUniform3f", jsr_gl_uniform3f),

    /* ── GLES2: int/pointer entry points, bound straight to the driver ─── */
    IMP("glAttachShader", glAttachShader),
    IMP("glBindBuffer", glBindBuffer),
    IMP("glBindTexture", glBindTexture),
    IMP("glBlendFunc", glBlendFunc),
    IMP("glBufferData", glBufferData),
    IMP("glBufferSubData", glBufferSubData),
    IMP("glCheckFramebufferStatus", glCheckFramebufferStatus),
    IMP("glClear", glClear),
    IMP("glClearStencil", glClearStencil),
    IMP("glColorMask", glColorMask),
    IMP("glCompileShader", glCompileShader),
    IMP("glCompressedTexImage2D", glCompressedTexImage2D),
    IMP("glCreateProgram", glCreateProgram),
    IMP("glCreateShader", glCreateShader),
    IMP("glCullFace", glCullFace),
    IMP("glDeleteFramebuffers", glDeleteFramebuffers),
    IMP("glDeleteProgram", glDeleteProgram),
    IMP("glDeleteShader", glDeleteShader),
    IMP("glDeleteTextures", glDeleteTextures),
    IMP("glDepthFunc", glDepthFunc),
    IMP("glDepthMask", glDepthMask),
    IMP("glDisable", glDisable),
    IMP("glDrawArrays", glDrawArrays),
    IMP("glEnable", glEnable),
    IMP("glEnableVertexAttribArray", glEnableVertexAttribArray),
    IMP("glFramebufferTexture2D", glFramebufferTexture2D),
    IMP("glGenBuffers", glGenBuffers),
    IMP("glGenFramebuffers", glGenFramebuffers),
    IMP("glGenTextures", glGenTextures),
    IMP("glGetAttribLocation", glGetAttribLocation),
    IMP("glGetIntegerv", glGetIntegerv),
    IMP("glGetProgramInfoLog", glGetProgramInfoLog),
    IMP("glGetProgramiv", glGetProgramiv),
    IMP("glGetShaderInfoLog", glGetShaderInfoLog),
    IMP("glGetShaderiv", glGetShaderiv),
    IMP("glGetString", glGetString),
    IMP("glGetUniformLocation", glGetUniformLocation),
    IMP("glLinkProgram", glLinkProgram),
    IMP("glPixelStorei", glPixelStorei),
    IMP("glReadPixels", glReadPixels),
    IMP("glScissor", glScissor),
    IMP("glShaderSource", glShaderSource),
    IMP("glStencilFunc", glStencilFunc),
    IMP("glStencilMask", glStencilMask),
    IMP("glStencilOp", glStencilOp),
    IMP("glTexImage2D", glTexImage2D),
    IMP("glTexParameteri", glTexParameteri),
    IMP("glUniform1i", glUniform1i),
    IMP("glUniformMatrix4fv", glUniformMatrix4fv),
    IMP("glUseProgram", glUseProgram),
    IMP("glVertexAttribPointer", glVertexAttribPointer),
    IMP("glViewport", glViewport),
};

const int a30_imports_count =
    (int)(sizeof(a30_imports) / sizeof(a30_imports[0]));
