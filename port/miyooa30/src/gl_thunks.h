/* gl_thunks.h -- soft-float ABI bridges for the float-taking GL entry points.
 *
 * libjetsetradio.so is armeabi-v7a soft-float: float arguments and return
 * values travel in the general-purpose registers.  This host and the system
 * libGLESv2 are hard-float (s0-s15 / d0-d7).  gl_thunks.c defines one
 * pcs("aapcs") wrapper per such GL import; imports_a30.c binds the import to
 * it.  Everything else in GL is int/pointer and needs no bridge.
 */
#ifndef JSR_GL_THUNKS_H
#define JSR_GL_THUNKS_H

#include <GLES2/gl2.h>

#ifndef JSR_SOFTFP
#define JSR_SOFTFP __attribute__((pcs("aapcs")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* a30.h declares these; repeated here so a user of the wrappers sees the
 * correct (soft-float) calling convention. */
void jsr_gl_init(void);
void jsr_gl_bind_framebuffer(unsigned target, unsigned fbo);

JSR_SOFTFP void jsr_gl_clear_color(GLfloat r, GLfloat g, GLfloat b, GLfloat a);
JSR_SOFTFP void jsr_gl_clear_depthf(GLfloat d);
JSR_SOFTFP void jsr_gl_polygon_offset(GLfloat factor, GLfloat units);
JSR_SOFTFP void jsr_gl_uniform1f(GLint location, GLfloat v0);
JSR_SOFTFP void jsr_gl_uniform2f(GLint location, GLfloat v0, GLfloat v1);
JSR_SOFTFP void jsr_gl_uniform3f(GLint location, GLfloat v0, GLfloat v1,
                                 GLfloat v2);

#ifdef __cplusplus
}
#endif

#endif /* JSR_GL_THUNKS_H */

/* Set while the engine is loading a stage; draw/clear submission is skipped so
 * the loader keeps the CPU (the last presented frame stays on screen). */
extern int a30_loading_skip;
void jsr_gl_clear(GLbitfield mask);
void jsr_gl_draw_arrays(GLenum mode, GLint first, GLsizei count);
