/* Android: the on-screen buttons and the test helpers (android.c). Empty on the desktop. */
#ifndef FX_TOUCH_H
#define FX_TOUCH_H
#ifdef __ANDROID__
/* buttons of player 1, bit j = key slot j (left, right, up, down, punch, kick): held now, or pressed since the last call, so
 * a short tap is not lost between two game ticks (the menus run at 15 Hz) */
unsigned touch_take(void);
void     android_args(int *argc, char **argv);  /* FX_NAME=value arguments become environment variables; log.txt */
enum { FXS_FIGHT = 1, FXS_PAUSED = 4, FXS_CINEMA = 8 };
extern volatile int g_fx_state;                 /* asked by the Java side: what the buttons should look like and do */
extern unsigned g_setting_event;                /* SDL event of the drop-down menu (GameActivity.nativeSetting): data1 = key, code = value */
void     android_open_menu(void);               /* GameActivity.openMenu: the drop-down menu (the controller's menu button) */
#else
#define touch_take() 0u
#endif
#endif
