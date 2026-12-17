# Android version

The same C code as on the PC; the Android parts are behind `#ifdef __ANDROID__`. Android 6.0 or later, arm64-v8a and armeabi-v7a.

## Building
No Gradle. Needed: Android SDK (build-tools, a platform 30+), NDK 27, JDK 17, CMake, Ninja, Python 3 and the SDL2 2.30.x sources.

```
python android/build.py --nodata   # without game files: FXFighterTurbo-nodata.apk
python android/build.py            # with your own game files inside: FXFighterTurbo.apk
```
The paths are found automatically or given in environment variables: `ANDROID_SDK`, `ANDROID_NDK`, `SDL2_SRC`, `JDK`, `WORK` (intermediate files,
default `build-android`), `OUT` (the APK) and `GAME` (the folder with `FIGHT.PAC`, `FIGHT.EXE`, `music/`, `video/`).

**The APK with game files contains copyrighted data: it is for your own use only, do not publish it.** Only the `--nodata` one may be published.
Both are signed with the machine's debug key (`~/.android/debug.keystore`) and use the same package name, so one can be installed over the other.

## Using it
- **Game files:** the APK with the game inside copies them out at the first start. In the other one, **Import game files** reads a folder or a ZIP file:
  `FIGHT.PAC` and `FIGHT.EXE` are required; `trackNN.ogg` / `.mp3` (music) and `*.brp`, `*.clt`, `*.pal` (videos) are optional. Folder names
  and upper or lower case do not matter, so the game's own folder, zipped, will do. They go to `Android/data/org.fxfighterport.turbo/files/`.
- **Launcher:** the settings of the Windows launcher (`options.cfg`), auto start after 10 seconds (any touch stops it, can be changed). A resolution below
  *Full* is drawn scaled up with sharp pixels, down to 320 x 200; it also helps a slow phone.
- **Buttons:** an eight-way ring on the left, PUNCH and KICK on the right (between the two: both). In the menus PUNCH selects. The small button at the top is
  BACK in the menus, PAUSE in a match, SKIP during videos; the phone's Back does the same. During a video, the credits or the demo a touch anywhere
  skips the current one. When the game comes back from the background during a match, the pause menu is waiting.
- **Controllers:** Bluetooth or USB; the on-screen buttons disappear while one is used. Two players: two controllers, or turn on *First controller is
  player 2* and player 1 plays by touch.
- **HD textures:** **Import HD textures** takes every PNG or TGA file from a folder or a ZIP file, whatever its folders are called, and puts them in
  `textures/`. The names are those of the export (`f4.png`, `floor_h3.png`, `pic3.png` ..., see the README). *Use HD textures* turns them off
  and on. Export the originals on the PC, or with *Export the textures as PNG*, which writes `textures_dump/` in the game's folder.

## How it works
- `src/glport.h`, `src/gles.c`: the desktop OpenGL calls on top of GLES 1.1. The triangles of `glBegin` / `glEnd` are collected and drawn only when a state
  really changes. `glPolygonMode(GL_LINE)` (the wire grid of arena 11) draws the edges. Textures whose size is not a power of two are passed on when
  the phone has `GL_OES_texture_npot`, otherwise resampled. On the desktop `cmake -DFX_GLSHIM=ON` sends everything through this layer, so its
  pictures can be compared with the plain build (they differ by rounding, at most 2 of 255).
- `src/android.c`, `src/touch.h`: the on-screen buttons (JNI). A press is kept until the next game tick reads it, because the menus run at 15 Hz.
- `android/app/java`: `LauncherActivity` (settings, import), `GameActivity` (SDL, in a process of its own), `TouchPad` (the buttons).

## Tests
The lines of `args.txt` in the game's folder are command-line options, `FX_NAME=value` lines become environment variables; output goes to `log.txt`:
```
adb shell "echo --demo > /sdcard/Android/data/org.fxfighterport.turbo/files/args.txt"
adb shell am start -n org.fxfighterport.turbo/.LauncherActivity
```

Tried on a OnePlus NE2215 (Android 15, 3216 x 1440, 60 frames per second): first start, launcher, intro video and skipping, main menu, character
selection, 1-player match, punches and kicks, pause menu, background and return, arena 11, 320 x 200, import of the game and of HD textures from a ZIP file.
Not tried: controllers, import from a folder, tournament and endurance by touch, 32-bit phones, Android 6-14.
