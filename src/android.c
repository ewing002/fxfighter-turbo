/* Android: the link between the Java side (GameActivity, TouchPad) and the game. */
#ifdef __ANDROID__
#include <SDL.h>
#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "touch.h"

static unsigned g_held, g_new;                  /* buttons down now; pressed since the last touch_take */
volatile int g_fx_state;

JNIEXPORT void JNICALL Java_org_fxfighterport_turbo_GameActivity_nativeTouch(JNIEnv *env, jclass cls, jint bits)
{
    (void)env; (void)cls;
    unsigned old = __atomic_exchange_n(&g_held, (unsigned)bits, __ATOMIC_SEQ_CST);
    __atomic_fetch_or(&g_new, (unsigned)bits & ~old, __ATOMIC_SEQ_CST);
}

JNIEXPORT jint JNICALL Java_org_fxfighterport_turbo_GameActivity_nativeState(JNIEnv *env, jclass cls)
{
    (void)env; (void)cls;
    return g_fx_state;
}

unsigned touch_take(void)
{
    unsigned held = __atomic_load_n(&g_held, __ATOMIC_SEQ_CST), b = held | __atomic_exchange_n(&g_new, 0u, __ATOMIC_SEQ_CST);
    if ((b & 3) == 3) b = (b & ~3u) | (held & 3);           /* slid from left to right: the new direction counts */
    if ((b & 12) == 12) b = (b & ~12u) | (held & 12);
    return b;
}

void android_args(int *argc, char **argv)
{
    int n = 1;
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");      /* or SDL would allow portrait too */
    for (int i = 1; i < *argc; i++) {
        char *eq = strncmp(argv[i], "FX_", 3) ? NULL : strchr(argv[i], '=');
        if (!eq) { argv[n++] = argv[i]; continue; }
        *eq = 0; setenv(argv[i], eq + 1, 1); *eq = '=';
    }
    *argc = n;
    if (n > 1) {                                /* what the game prints goes to log.txt next to FIGHT.PAC */
        char p[1100]; snprintf(p, sizeof p, "%s", argv[1]);
        char *s = strrchr(p, '/');
        if (!s) return;
        snprintf(s, sizeof p - (size_t)(s - p), "/log.txt");
        if (freopen(p, "w", stdout)) setvbuf(stdout, NULL, _IOLBF, 0);
        dup2(fileno(stdout), fileno(stderr));
    }
}
#endif
