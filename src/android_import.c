/* Android: the launcher's import (LauncherActivity.nativeImport) runs gamefiles.c, the same code as on the PC. libimport.so. */
#include <jni.h>
#include <stdio.h>
#include <string.h>
#include "gamefiles.h"

JNIEXPORT jstring JNICALL Java_org_fxfighterport_turbo_LauncherActivity_nativeImport(JNIEnv *env, jclass cls, jobjectArray files, jobjectArray names, jstring dest)
{
    (void)cls;
    const char *d = (*env)->GetStringUTFChars(env, dest, NULL);
    gf_begin(d);
    (*env)->ReleaseStringUTFChars(env, dest, d);
    jsize n = (*env)->GetArrayLength(env, files);
    for (jsize i = 0; i < n; i++) {
        jstring f = (jstring)(*env)->GetObjectArrayElement(env, files, i), m = (jstring)(*env)->GetObjectArrayElement(env, names, i);
        const char *fp = (*env)->GetStringUTFChars(env, f, NULL), *mp = (*env)->GetStringUTFChars(env, m, NULL);
        gf_add(fp, mp);
        (*env)->ReleaseStringUTFChars(env, f, fp); (*env)->ReleaseStringUTFChars(env, m, mp);
        (*env)->DeleteLocalRef(env, f); (*env)->DeleteLocalRef(env, m);
    }
    const char *why = gf_run();
    char r[700];
    if (*why) strncpy(r, why, sizeof r - 1); else snprintf(r, sizeof r, ":%d %d", gf_count(0), gf_count(1));     /* ":" files, tracks */
    r[sizeof r - 1] = 0;
    return (*env)->NewStringUTF(env, r);
}
