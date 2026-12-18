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

/* ---------------------------------------------------------------- the drop-down menu (PlayMenu.java) */
unsigned g_setting_event;
extern float osd_right;                         /* osd.c */
/* from Java's UI thread: handed to the game's thread as an event (osdright: the place of the menu button, at once) */
JNIEXPORT void JNICALL Java_org_fxfighterport_turbo_GameActivity_nativeSetting(JNIEnv *env, jclass c, jstring key, jint value)
{
    (void)c;
    const char *k = (*env)->GetStringUTFChars(env, key, NULL);
    if (!strcmp(k, "osdright")) osd_right = (float)value;
    else if (g_setting_event && g_setting_event != (unsigned)-1) {
        SDL_Event e;
        SDL_zero(e);
        e.type = g_setting_event;
        e.user.code = value;
        e.user.data1 = SDL_strdup(k);
        if (SDL_PushEvent(&e) != 1) SDL_free(e.user.data1);
    }
    (*env)->ReleaseStringUTFChars(env, key, k);
}

/* The text drawn by Android itself in its own typeface (Roboto): GameActivity.renderText returns {width, height, ARGB pixels ...} */
int android_render_text(const char *utf8, int size, int *w, int *h, unsigned char **alpha)
{
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    jobject act = (jobject)SDL_AndroidGetActivity();
    if (!env || !act) return 0;
    jclass c = (*env)->GetObjectClass(env, act);
    jmethodID m = (*env)->GetMethodID(env, c, "renderText", "(Ljava/lang/String;I)[I");
    int ok = 0;
    if (m) {
        jstring js = (*env)->NewStringUTF(env, utf8);
        jintArray arr = (jintArray)(*env)->CallObjectMethod(env, act, m, js, (jint)size);
        if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
        else if (arr) {
            jsize n = (*env)->GetArrayLength(env, arr);
            jint *p = (*env)->GetIntArrayElements(env, arr, NULL);
            if (n > 2 && p[0] > 0 && p[1] > 0 && (long)p[0] * p[1] == n - 2 && (*alpha = malloc((size_t)(n - 2)))) {
                for (jsize i = 2; i < n; i++) (*alpha)[i - 2] = (unsigned char)((unsigned)p[i] >> 24);
                *w = p[0]; *h = p[1]; ok = 1;
            }
            (*env)->ReleaseIntArrayElements(env, arr, p, JNI_ABORT);
            (*env)->DeleteLocalRef(env, arr);
        }
        (*env)->DeleteLocalRef(env, js);
    } else if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->DeleteLocalRef(env, c);
    (*env)->DeleteLocalRef(env, act);
    return ok;
}

void android_open_menu(void)
{
    JNIEnv *env = SDL_AndroidGetJNIEnv();
    jobject act = (jobject)SDL_AndroidGetActivity();
    if (!env || !act) return;
    jclass c = (*env)->GetObjectClass(env, act);
    jmethodID m = (*env)->GetMethodID(env, c, "openMenu", "()V");
    if (m) (*env)->CallVoidMethod(env, act, m);
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->DeleteLocalRef(env, c);
    (*env)->DeleteLocalRef(env, act);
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
