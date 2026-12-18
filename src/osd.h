/* Text over the game picture (OpenGL): short messages (a setting was changed, a screenshot was saved ...) and the FPS counter.
 * The letters are the system's own typeface (Segoe UI on Windows, Roboto on Android), drawn by the system into a bitmap that is kept
 * as a texture; elsewhere a simple built-in font is used. */
#pragma once
void osd_show(const char *s);           /* a message at the top for about two seconds */
extern int osd_fps;                     /* fxfighter.ini fps=1, Ctrl+F11: frames per second in the corner */
extern float osd_right;                 /* pixels to leave free at the right of the FPS counter (Android: the menu button) */
void osd_draw(int w, int h);            /* once per frame, after the game picture, at the window's size; keeps the GL state */
const char *osd_fps_text(void);         /* "123 FPS", or "" */
