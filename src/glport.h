/*
 * OpenGL: SDL_opengl.h on the desktop. On Android GLES 1.1 plus a thin layer (gles.c) with the desktop calls GLES does not
 * have (glBegin / glEnd, glOrtho, glPushAttrib, glPolygonMode ...). It collects the triangles and draws only when a state
 * really changes. FX_GLSHIM on the desktop (cmake -DFX_GLSHIM=ON) sends everything through the same layer, so that its
 * pictures can be compared with those of the plain build.
 */
#ifndef FX_GLPORT_H
#define FX_GLPORT_H
#include <SDL.h>
#if defined(__ANDROID__) && !defined(FX_GLSHIM)
#define FX_GLSHIM
#endif

#ifndef __ANDROID__
#include <SDL_opengl.h>
#else
#include <GLES/gl.h>
#include <GLES/glext.h>
#ifndef APIENTRY
#define APIENTRY
#endif
#define GL_QUADS            0x0007
#define GL_CLAMP            GL_CLAMP_TO_EDGE
#define GL_FILL             0x1B02
#define GL_LINE             0x1B01
#define GL_ENABLE_BIT       0x2000
#define GL_CURRENT_BIT      0x0001
#define GL_ALL_ATTRIB_BITS  0xFFFFF
#define GL_SOURCE0_RGB      GL_SRC0_RGB
#define GL_SOURCE1_RGB      GL_SRC1_RGB
#define GL_SOURCE2_RGB      GL_SRC2_RGB
#define GL_SOURCE0_ALPHA    GL_SRC0_ALPHA
#define GL_RGBA8            0x8058
#define GL_DEPTH_COMPONENT16 0x81A5
#define GL_DEPTH_COMPONENT24 0x81A6
#endif

#ifndef FX_GLSHIM
#define fx_gl_flush() ((void)0)
#else
void fx_gl_flush(void);                         /* draws the triangles collected so far */
void fx_glBegin(GLenum mode);
void fx_glEnd(void);
void fx_glVertex3f(GLfloat x, GLfloat y, GLfloat z);
void fx_glNormal3f(GLfloat x, GLfloat y, GLfloat z);
void fx_glTexCoord2f(GLfloat u, GLfloat v);
void fx_glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a);
void fx_glEnable(GLenum cap);
void fx_glDisable(GLenum cap);
void fx_glBindTexture(GLenum t, GLuint tex);
void fx_glDeleteTextures(GLsizei n, const GLuint *t);
void fx_glTexImage2D(GLenum t, GLint lv, GLint ifmt, GLsizei w, GLsizei h, GLint b, GLenum fmt, GLenum type, const void *px);
void fx_glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, void *px);
void APIENTRY fx_glActiveTexture(GLenum unit);
void fx_glPolygonMode(GLenum mode);
void fx_glPushAttrib(void);
void fx_glPopAttrib(void);

#define glBegin             fx_glBegin
#define glEnd               fx_glEnd
#define glVertex3f          fx_glVertex3f
#define glVertex2f(x, y)    fx_glVertex3f((x), (y), 0)
#define glNormal3f          fx_glNormal3f
#define glNormal3fv(n)      fx_glNormal3f((n)[0], (n)[1], (n)[2])
#define glTexCoord2f        fx_glTexCoord2f
#define glColor4f           fx_glColor4f
#define glColor3f(r, g, b)  fx_glColor4f((r), (g), (b), 1)
#define glColor3ub(r, g, b) fx_glColor4f((GLfloat)(r) / 255.0f, (GLfloat)(g) / 255.0f, (GLfloat)(b) / 255.0f, 1)
#define glEnable            fx_glEnable
#define glDisable           fx_glDisable
#define glBindTexture       fx_glBindTexture
#define glDeleteTextures    fx_glDeleteTextures
#define glTexImage2D        fx_glTexImage2D
#define glReadPixels        fx_glReadPixels
#define glPolygonMode(f, m) fx_glPolygonMode(m)
#define glPushAttrib(m)     fx_glPushAttrib()
#define glPopAttrib         fx_glPopAttrib

#ifdef __ANDROID__
#define FX_ORTHO            glOrthof
#define FX_FRUSTUM          glFrustumf
#define glColorMaterial(f, m) ((void)0)         /* always AMBIENT_AND_DIFFUSE on both sides in GLES */
#else
#define FX_ORTHO            glOrtho
#define FX_FRUSTUM          glFrustum
#endif

/* everything that changes a state: what has been collected is drawn first */
#define glOrtho(l, r, b, t, n, f)   (fx_gl_flush(), FX_ORTHO((l), (r), (b), (t), (n), (f)))
#define glFrustum(l, r, b, t, n, f) (fx_gl_flush(), FX_FRUSTUM((l), (r), (b), (t), (n), (f)))
#define glLightModeli(p, v)         (fx_gl_flush(), glLightModelf((p), (GLfloat)(v)))
#define glMatrixMode(m)             (fx_gl_flush(), glMatrixMode(m))
#define glLoadIdentity()            (fx_gl_flush(), glLoadIdentity())
#define glMultMatrixf(m)            (fx_gl_flush(), glMultMatrixf(m))
#define glPushMatrix()              (fx_gl_flush(), glPushMatrix())
#define glPopMatrix()               (fx_gl_flush(), glPopMatrix())
#define glTranslatef(x, y, z)       (fx_gl_flush(), glTranslatef((x), (y), (z)))
#define glRotatef(a, x, y, z)       (fx_gl_flush(), glRotatef((a), (x), (y), (z)))
#define glScalef(x, y, z)           (fx_gl_flush(), glScalef((x), (y), (z)))
#define glViewport(x, y, w, h)      (fx_gl_flush(), glViewport((x), (y), (w), (h)))
#define glClear(m)                  (fx_gl_flush(), glClear(m))
#define glDepthMask(m)              (fx_gl_flush(), glDepthMask(m))
#define glCullFace(f)               (fx_gl_flush(), glCullFace(f))
#define glBlendFunc(s, d)           (fx_gl_flush(), glBlendFunc((s), (d)))
#define glAlphaFunc(f, r)           (fx_gl_flush(), glAlphaFunc((f), (r)))
#define glPolygonOffset(f, u)       (fx_gl_flush(), glPolygonOffset((f), (u)))
#define glLightfv(l, p, v)          (fx_gl_flush(), glLightfv((l), (p), (v)))
#define glMaterialfv(f, p, v)       (fx_gl_flush(), glMaterialfv((f), (p), (v)))
#define glTexEnvi(t, p, v)          (fx_gl_flush(), glTexEnvi((t), (p), (v)))
#define glTexEnvfv(t, p, v)         (fx_gl_flush(), glTexEnvfv((t), (p), (v)))
#define glTexParameteri(t, p, v)    (fx_gl_flush(), glTexParameteri((t), (p), (v)))
#define glTexSubImage2D(...)        (fx_gl_flush(), glTexSubImage2D(__VA_ARGS__))
#define SDL_GL_SwapWindow(w)        (fx_gl_flush(), SDL_GL_SwapWindow(w))
#endif
#endif
