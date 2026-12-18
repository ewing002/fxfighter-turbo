/* Importing the game's files from the player's own copy, with no other program: folders, the files themselves, CD images (.iso, or raw
 * .bin with or without its .cue: the data track's files, and the audio tracks as music/trackNN.wav) and the installer's archive on the CD
 * (WINFIGHT.Z, InstallShield 3 with PKWare DCL compression: FIGHT.PAC and FIGHT.EXE are in it). Only what the game needs is copied:
 * FIGHT.PAC, FIGHT.EXE, video/<name>.brp|.clt|.pal, music/trackNN.ogg|.mp3|.wav. Used by the PC launcher (launcher.c) and, through JNI,
 * by the Android one (android/jni_import.c). */
#pragma once
void gf_begin(const char *dest);                     /* the game's folder (FIGHT.PAC goes there) */
void gf_add(const char *path, const char *name);     /* a file (name: what it is called, for its kind; NULL = from the path) or a folder */
const char *gf_run(void);                            /* imports what was added: "" or what is wrong (English; T() it) */
int gf_count(int what);                              /* after gf_run: 0 files written, 1 music tracks made from the CD, 2 failures */
