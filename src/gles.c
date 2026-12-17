/*
 * The desktop OpenGL calls that GLES 1.1 does not have (see glport.h). The triangles of glBegin / glEnd are collected in one
 * array and drawn (fx_gl_flush) only when a state really changes, so the faces of a model go out in one or two calls.
 * This file talks to the real GL, so it does not include glport.h.
 */
#if defined(__ANDROID__) || defined(FX_GLSHIM)
#include <SDL.h>
#ifdef __ANDROID__
#include <GLES/gl.h>
#include <GLES/glext.h>
#define APIENTRY
#else
#include <SDL_opengl.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { GLfloat p[3], n[3], t[2]; GLubyte c[4]; } Vtx;
#define VMAX 12288                              /* divisible by 6: a whole number of triangles and quads */
static Vtx g_v[VMAX];
static int g_nv, g_mode, g_qn;                  /* g_qn: vertices of the quad being collected */
static Vtx g_q[4];
static Vtx g_cur = { { 0, 0, 0 }, { 0, 0, 1 }, { 0, 0 }, { 255, 255, 255, 255 } };
static int g_arrays, g_line;                    /* g_line: glPolygonMode(GL_LINE) */

void fx_gl_flush(void)
{
    if (!g_nv) return;
    if (!g_arrays) {
        g_arrays = 1;
        glEnableClientState(GL_VERTEX_ARRAY); glEnableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY); glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(3, GL_FLOAT, sizeof(Vtx), g_v[0].p);
        glNormalPointer(GL_FLOAT, sizeof(Vtx), g_v[0].n);
        glTexCoordPointer(2, GL_FLOAT, sizeof(Vtx), g_v[0].t);
        glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vtx), g_v[0].c);
    }
    int n = g_nv;
    g_nv = 0;
    if (!g_line) { glDrawArrays(GL_TRIANGLES, 0, n); return; }
    static GLushort idx[VMAX * 2];              /* the three edges of every triangle */
    int k = 0;
    for (int i = 0; i + 2 < n; i += 3)
        for (int e = 0; e < 3; e++) { idx[k++] = (GLushort)(i + e); idx[k++] = (GLushort)(i + (e + 1) % 3); }
    glDrawElements(GL_LINES, k, GL_UNSIGNED_SHORT, idx);
}

void fx_glBegin(GLenum mode) { g_mode = (int)mode; g_qn = 0; }
void fx_glEnd(void) { }

void fx_glVertex3f(GLfloat x, GLfloat y, GLfloat z)
{
    g_cur.p[0] = x; g_cur.p[1] = y; g_cur.p[2] = z;
    if (g_mode == 7) {                          /* GL_QUADS: two triangles */
        g_q[g_qn++] = g_cur;
        if (g_qn < 4) return;
        g_qn = 0;
        if (g_nv > VMAX - 6) fx_gl_flush();
        g_v[g_nv++] = g_q[0]; g_v[g_nv++] = g_q[1]; g_v[g_nv++] = g_q[2];
        g_v[g_nv++] = g_q[0]; g_v[g_nv++] = g_q[2]; g_v[g_nv++] = g_q[3];
        return;
    }
    if (g_nv >= VMAX) fx_gl_flush();            /* GL_TRIANGLES: full only between two triangles */
    g_v[g_nv++] = g_cur;
}

void fx_glNormal3f(GLfloat x, GLfloat y, GLfloat z) { g_cur.n[0] = x; g_cur.n[1] = y; g_cur.n[2] = z; }
void fx_glTexCoord2f(GLfloat u, GLfloat v) { g_cur.t[0] = u; g_cur.t[1] = v; }

static GLubyte ub(GLfloat f) { return (GLubyte)(f <= 0 ? 0 : f >= 1 ? 255 : (int)(f * 255.0f + 0.5f)); }
void fx_glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a)
{
    g_cur.c[0] = ub(r); g_cur.c[1] = ub(g); g_cur.c[2] = ub(b); g_cur.c[3] = ub(a);
}

void fx_glPolygonMode(GLenum mode)
{
    int line = mode == 0x1B01;                  /* GL_LINE */
    if (line != g_line) { fx_gl_flush(); g_line = line; }
}

/* ---- states: setting the same value again draws nothing ---- */
static const GLenum CAPS[] = { GL_TEXTURE_2D, GL_LIGHTING, GL_DEPTH_TEST, GL_BLEND, GL_ALPHA_TEST, GL_CULL_FACE, GL_SCISSOR_TEST,
                               GL_POLYGON_OFFSET_FILL, GL_COLOR_MATERIAL, GL_NORMALIZE, GL_LIGHT0, GL_FOG };
#define NCAP ((int)(sizeof CAPS / sizeof *CAPS))
static signed char g_cap[NCAP];
static int    g_cap_init, g_unit;               /* g_unit: 0 = the first texture unit */
static GLuint g_bound;

static void set_cap(GLenum cap, int on)
{
    if (!g_cap_init) { g_cap_init = 1; for (int i = 0; i < NCAP; i++) g_cap[i] = glIsEnabled(CAPS[i]) ? 1 : 0; }
    if (!(g_unit && cap == GL_TEXTURE_2D))      /* texturing of the second unit is not in the table */
        for (int i = 0; i < NCAP; i++)
            if (CAPS[i] == cap) { if (g_cap[i] == on) return; g_cap[i] = (signed char)on; break; }
    fx_gl_flush();
    if (on) glEnable(cap); else glDisable(cap);
}
void fx_glEnable(GLenum cap)  { set_cap(cap, 1); }
void fx_glDisable(GLenum cap) { set_cap(cap, 0); }

void APIENTRY fx_glActiveTexture(GLenum unit)
{
    fx_gl_flush();
    g_unit = (int)(unit - GL_TEXTURE0);
#ifdef __ANDROID__
    glActiveTexture(unit);
#else
    static void (APIENTRY *at)(GLenum);
    if (!at) at = (void (APIENTRY *)(GLenum))SDL_GL_GetProcAddress("glActiveTexture");
    if (at) at(unit);
#endif
}

void fx_glBindTexture(GLenum t, GLuint tex)
{
    if (!g_unit) { if (tex == g_bound) return; g_bound = tex; }
    fx_gl_flush();
    glBindTexture(t, tex);
}

void fx_glDeleteTextures(GLsizei n, const GLuint *t)
{
    fx_gl_flush();
    for (int i = 0; i < n; i++) if (t[i] == g_bound) g_bound = 0;
    glDeleteTextures(n, t);
}

/* GLES 1.1 only promises power of two sizes. Phones usually take the others as well (GL_OES_texture_npot); where they do not,
 * the picture is resampled (the UVs are 0..1, they stay the same). FX_POT=1 forces it, for tests. */
static int npot_ok(void)
{
    static int ok = -1;
    if (ok < 0) {
#ifdef __ANDROID__
        const char *e = (const char *)glGetString(GL_EXTENSIONS);
        ok = e && strstr(e, "GL_OES_texture_npot") != NULL;
#else
        ok = 1;
#endif
        if (getenv("FX_POT")) ok = 0;
        printf("textures of any size: %s\n", ok ? "yes" : "no, resampled");
    }
    return ok;
}

void fx_glTexImage2D(GLenum t, GLint lv, GLint ifmt, GLsizei w, GLsizei h, GLint b, GLenum fmt, GLenum type, const void *px)
{
    (void)ifmt;                                 /* must be equal to the format in GLES */
    fx_gl_flush();
    int pw = 1, ph = 1;
    while (pw < w) pw <<= 1;
    while (ph < h) ph <<= 1;
    if ((pw != w || ph != h) && !npot_ok() && px && type == GL_UNSIGNED_BYTE && (fmt == GL_RGBA || fmt == GL_RGB)) {
        int bp = fmt == GL_RGBA ? 4 : 3;
        uint8_t *o = malloc((size_t)pw * ph * bp);
        if (o) {
            const uint8_t *s = px;
            for (int y = 0; y < ph; y++)
                for (int x = 0; x < pw; x++)
                    memcpy(o + ((size_t)y * pw + x) * bp, s + ((size_t)(y * h / ph) * w + x * w / pw) * bp, (size_t)bp);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(t, lv, (GLint)fmt, pw, ph, b, fmt, type, o);
            free(o);
            return;
        }
    }
    glTexImage2D(t, lv, (GLint)fmt, w, h, b, fmt, type, px);
}

void fx_glReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, void *px)
{
    fx_gl_flush();
    if (fmt != GL_RGB) { glReadPixels(x, y, w, h, fmt, type, px); return; }
    uint8_t *q = malloc((size_t)w * h * 4), *o = px;       /* GLES only promises RGBA */
    if (!q) return;
    glReadPixels(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, q);
    for (size_t i = 0; i < (size_t)w * h; i++) { o[i * 3] = q[i * 4]; o[i * 3 + 1] = q[i * 4 + 1]; o[i * 3 + 2] = q[i * 4 + 2]; }
    free(q);
}

/* one level, for sprfx.c and the low-resolution picture: saves the enables and the colour */
static signed char g_sv_cap[NCAP];
static GLubyte g_sv_col[4];
void fx_glPushAttrib(void) { memcpy(g_sv_cap, g_cap, sizeof g_cap); memcpy(g_sv_col, g_cur.c, 4); }
void fx_glPopAttrib(void)
{
    for (int i = 0; i < NCAP; i++) set_cap(CAPS[i], g_sv_cap[i]);
    memcpy(g_cur.c, g_sv_col, 4);
}
#endif
