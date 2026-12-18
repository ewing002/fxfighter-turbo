/* See osd.h. Drawn with the fixed-function calls of glport.h, so it works through the Android GLES 1.1 layer too. */
#include "osd.h"
#include "glport.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the system's typeface: an alpha bitmap of the text (NULL: not available) */
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
static unsigned char *text_bitmap(const char *utf8, int size, int *w, int *h)
{
    wchar_t ws[200];
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, ws, 200) - 1;
    if (n <= 0) return NULL;
    HDC dc = CreateCompatibleDC(NULL);
    HFONT f = CreateFontW(-size, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    HGDIOBJ old = SelectObject(dc, f);
    SIZE e;
    GetTextExtentPoint32W(dc, ws, n, &e);
    int bw = e.cx + 4, bh = e.cy + 4;
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), bw, -bh, 1, 32, BI_RGB, 0, 0, 0, 0, 0 }, { { 0, 0, 0, 0 } } };
    unsigned *bits = NULL;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    HGDIOBJ ob = SelectObject(dc, bm);
    unsigned char *a = NULL;
    if (bits) {
        memset(bits, 0, 4u * bw * bh);
        SetTextColor(dc, RGB(255, 255, 255)); SetBkMode(dc, TRANSPARENT);
        TextOutW(dc, 2, 2, ws, n);
        GdiFlush();
        if ((a = malloc((size_t)bw * bh)))
            for (int i = 0; i < bw * bh; i++) {
                unsigned p = bits[i], r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
                a[i] = (unsigned char)(r > g ? (r > b ? r : b) : (g > b ? g : b));
            }
        *w = bw; *h = bh;
    }
    SelectObject(dc, ob); SelectObject(dc, old);
    DeleteObject(bm); DeleteObject(f); DeleteDC(dc);
    return a;
}
#elif defined(__ANDROID__)
int android_render_text(const char *utf8, int size, int *w, int *h, unsigned char **alpha);     /* android.c: GameActivity.renderText */
static unsigned char *text_bitmap(const char *utf8, int size, int *w, int *h)
{
    unsigned char *a = NULL;
    return android_render_text(utf8, size, w, h, &a) ? a : NULL;
}
#else
static unsigned char *text_bitmap(const char *utf8, int size, int *w, int *h) { (void)utf8; (void)size; (void)w; (void)h; return NULL; }
#endif

/* ---- the built-in font (5 x 7 capitals), where there is no system typeface */
static const struct { char c; unsigned char rows[7]; } font[] = {
    { 'A', { 14, 17, 17, 31, 17, 17, 17 } }, { 'B', { 30, 17, 17, 30, 17, 17, 30 } }, { 'C', { 14, 17, 16, 16, 16, 17, 14 } },
    { 'D', { 30, 17, 17, 17, 17, 17, 30 } }, { 'E', { 31, 16, 16, 30, 16, 16, 31 } }, { 'F', { 31, 16, 16, 30, 16, 16, 16 } },
    { 'G', { 14, 17, 16, 23, 17, 17, 15 } }, { 'H', { 17, 17, 17, 31, 17, 17, 17 } }, { 'I', { 14, 4, 4, 4, 4, 4, 14 } },
    { 'J', { 7, 2, 2, 2, 2, 18, 12 } }, { 'K', { 17, 18, 20, 24, 20, 18, 17 } }, { 'L', { 16, 16, 16, 16, 16, 16, 31 } },
    { 'M', { 17, 27, 21, 21, 17, 17, 17 } }, { 'N', { 17, 17, 25, 21, 19, 17, 17 } }, { 'O', { 14, 17, 17, 17, 17, 17, 14 } },
    { 'P', { 30, 17, 17, 30, 16, 16, 16 } }, { 'Q', { 14, 17, 17, 17, 21, 18, 13 } }, { 'R', { 30, 17, 17, 30, 20, 18, 17 } },
    { 'S', { 15, 16, 16, 14, 1, 1, 30 } }, { 'T', { 31, 4, 4, 4, 4, 4, 4 } }, { 'U', { 17, 17, 17, 17, 17, 17, 14 } },
    { 'V', { 17, 17, 17, 17, 17, 10, 4 } }, { 'W', { 17, 17, 17, 21, 21, 21, 10 } }, { 'X', { 17, 17, 10, 4, 10, 17, 17 } },
    { 'Y', { 17, 17, 10, 4, 4, 4, 4 } }, { 'Z', { 31, 1, 2, 4, 8, 16, 31 } },
    { '0', { 14, 17, 19, 21, 25, 17, 14 } }, { '1', { 4, 12, 4, 4, 4, 4, 14 } }, { '2', { 14, 17, 1, 2, 4, 8, 31 } },
    { '3', { 31, 2, 4, 2, 1, 17, 14 } }, { '4', { 2, 6, 10, 18, 31, 2, 2 } }, { '5', { 31, 16, 30, 1, 1, 17, 14 } },
    { '6', { 6, 8, 16, 30, 17, 17, 14 } }, { '7', { 31, 1, 2, 4, 8, 8, 8 } }, { '8', { 14, 17, 17, 14, 17, 17, 14 } },
    { '9', { 14, 17, 17, 15, 1, 2, 12 } }, { '%', { 24, 25, 2, 4, 8, 19, 3 } }, { ':', { 0, 12, 12, 0, 12, 12, 0 } },
    { '-', { 0, 0, 0, 31, 0, 0, 0 } }, { '+', { 0, 4, 4, 31, 4, 4, 0 } }, { '.', { 0, 0, 0, 0, 0, 12, 12 } },
    { ',', { 0, 0, 0, 0, 12, 4, 8 } }, { '(', { 2, 4, 8, 8, 8, 4, 2 } }, { ')', { 8, 4, 2, 2, 2, 4, 8 } },
    { '/', { 0, 1, 2, 4, 8, 16, 0 } }, { 'x', { 0, 17, 10, 4, 10, 17, 0 } },
};
static unsigned char *pixel_bitmap(const char *s, int size, int *w, int *h)
{
    int px = size / 9 < 1 ? 1 : size / 9, n = 0;
    char up[100];
    for (const unsigned char *p = (const unsigned char *)s; *p && n < 99; p++)
        if (*p < 0x80) up[n++] = *p == 'x' ? 'x' : (char)toupper(*p);
        else if ((*p & 0xC0) == 0xC0) up[n++] = '?';                      /* one mark per UTF-8 letter */
    up[n] = 0;
    int bw = (n * 6 + 2) * px, bh = 11 * px;
    unsigned char *a = calloc((size_t)bw * bh, 1);
    if (!a) return NULL;
    for (int i = 0; i < n; i++)
        for (size_t g = 0; g < sizeof font / sizeof font[0]; g++) {
            if (font[g].c != up[i]) continue;
            for (int r = 0; r < 7; r++)
                for (int c = 0; c < 5; c++)
                    if (font[g].rows[r] & (16 >> c))
                        for (int y = 0; y < px; y++) memset(a + (size_t)((2 + r) * px + y) * bw + (1 + i * 6 + c) * px, 255, (size_t)px);
        }
    *w = bw; *h = bh;
    return a;
}

/* ---- the textures of the texts in use */
static int pot(int v) { int p = 1; while (p < v) p <<= 1; return p; }
static struct { GLuint tex; char text[100]; int size, w, h, tw, th; unsigned used; } cache[24];
static unsigned frame;

static int text_tex(const char *s, int size)
{
    int oldest = 0;
    if (!*s || strlen(s) > 90) return -1;
    for (int i = 0; i < 24; i++) {
        if (cache[i].tex && cache[i].size == size && !strcmp(cache[i].text, s)) { cache[i].used = frame; return i; }
        if (!cache[i].tex) oldest = i;
        else if (cache[oldest].tex && cache[i].used < cache[oldest].used) oldest = i;
    }
    int w = 0, h = 0;
    unsigned char *a = text_bitmap(s, size, &w, &h);
    if (!a) a = pixel_bitmap(s, size, &w, &h);
    if (!a) return -1;
    int tw = pot(w), th = pot(h);
    unsigned char *rgba = calloc((size_t)tw * th, 4);
    if (!rgba) { free(a); return -1; }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            unsigned char *p = rgba + 4 * ((size_t)y * tw + x);
            p[0] = p[1] = p[2] = 255; p[3] = a[(size_t)y * w + x];
        }
    free(a);
    if (cache[oldest].tex) glDeleteTextures(1, &cache[oldest].tex);
    glGenTextures(1, &cache[oldest].tex);
    glBindTexture(GL_TEXTURE_2D, cache[oldest].tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tw, th, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    free(rgba);
    cache[oldest].size = size; cache[oldest].w = w; cache[oldest].h = h; cache[oldest].tw = tw; cache[oldest].th = th;
    cache[oldest].used = frame;
    snprintf(cache[oldest].text, sizeof cache[oldest].text, "%s", s);
    return oldest;
}

static void quad(float x, float y, float w, float h, float r, float g, float b, float a)
{
    glDisable(GL_TEXTURE_2D);
    glColor4f(r, g, b, a);
    glBegin(GL_QUADS);
    glVertex2f(x, y); glVertex2f(x + w, y); glVertex2f(x + w, y + h); glVertex2f(x, y + h);
    glEnd();
}

/* the text with its top left corner at (x, y); returns its width */
static float text(const char *s, float x, float y, int size, float r, float g, float b, float a)
{
    int i = text_tex(s, size);
    if (i < 0) return 0;
    float u = (float)cache[i].w / cache[i].tw, v = (float)cache[i].h / cache[i].th, w = (float)cache[i].w, h = (float)cache[i].h;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, cache[i].tex);
    glColor4f(r, g, b, a);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2f(x, y);
    glTexCoord2f(u, 0); glVertex2f(x + w, y);
    glTexCoord2f(u, v); glVertex2f(x + w, y + h);
    glTexCoord2f(0, v); glVertex2f(x, y + h);
    glEnd();
    return w;
}
static void text_size(const char *s, int size, float *w, float *h)
{
    int i = text_tex(s, size);
    *w = i < 0 ? 0 : (float)cache[i].w;
    *h = i < 0 ? 0 : (float)cache[i].h;
}

/* ---- state */
static char msg[120];
static unsigned until;
int osd_fps;
float osd_right;
static char fps_text[24];
const char *osd_fps_text(void) { return osd_fps ? fps_text : ""; }

static void count_fps(void)
{
    static Uint64 from;
    static int n;
    Uint64 now = SDL_GetPerformanceCounter(), f = SDL_GetPerformanceFrequency();
    if (!from || now - from > 3 * f) { from = now; n = 0; return; }
    n++;
    if (now - from >= f / 2) { snprintf(fps_text, sizeof fps_text, "%.0f FPS", (double)n * (double)f / (double)(now - from)); from = now; n = 0; }
}

void osd_show(const char *s) { snprintf(msg, sizeof msg, "%s", s); until = SDL_GetTicks() + 1800; }

void osd_draw(int w, int h)
{
    unsigned now = SDL_GetTicks();
    frame++;
    if (osd_fps) count_fps();
    if (msg[0] && (int)(until - now) <= 0) msg[0] = 0;
    if (!msg[0] && !(osd_fps && fps_text[0])) return;
    int size = h / 30 < 13 ? 13 : h / 30;
    float fade = (int)(until - now) < 300 ? (float)(int)(until - now) / 300.0f : 1.0f, pad = (float)size * 0.4f;

    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST); glDisable(GL_DEPTH_TEST); glDisable(GL_LIGHTING); glDisable(GL_CULL_FACE);
    glDisable(GL_FOG); glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glOrtho(0, w, h, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();

    if (osd_fps && fps_text[0]) {
        float tw, th;
        text_size(fps_text, size, &tw, &th);
        float x = (float)w - tw - pad * 2 - osd_right, y = pad;
        quad(x - pad, y, tw + pad * 2, th, 0, 0, 0, 0.6f);
        text(fps_text, x, y, size, 0.47f, 1.0f, 0.47f, 1);
    }
    if (msg[0]) {
        float tw, th;
        text_size(msg, size, &tw, &th);
        float x = ((float)w - tw) / 2, y = (float)h * 0.07f;
        quad(x - pad * 2, y, tw + pad * 4, th, 0, 0, 0, 0.66f * fade);
        text(msg, x, y, size, 1, 1, 1, fade);
    }

    glBindTexture(GL_TEXTURE_2D, 0);
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW); glPopMatrix();
    glColor4f(1, 1, 1, 1);
    glPopAttrib();
}
