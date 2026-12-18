"""Android build without Gradle: CMake + NDK -> libSDL2.so, libmain.so; javac, d8, aapt2 -> APK, signed with the debug key.
Usage:  python android/build.py --nodata   without game files (can be published; the launcher imports them)
        python android/build.py            with your own game files inside (copyrighted: for your own use only!)
Environment: ANDROID_SDK, ANDROID_NDK, SDL2_SRC (SDL 2.30.x sources), JDK (17), GAME (folder with FIGHT.PAC, FIGHT.EXE and, if you
have them, music/ and video/), WORK (intermediate files), OUT (the APK)."""
import glob, os, shutil, subprocess, sys, zipfile
VER = '1.6'                     # the version: the same as VERSION in src/launcher.c; raise both together
VC = 2                          # its number for Android (versionCode), one more with every release
A = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(A)
env = os.environ.get
NODATA = '--nodata' in sys.argv
WIN = os.name == 'nt'
EXE, BAT = ('.exe', '.bat') if WIN else ('', '')
SDK = env('ANDROID_SDK') or env('ANDROID_HOME') or ('C:/Android' if WIN else os.path.expanduser('~/Android/Sdk'))
NDK = env('ANDROID_NDK') or (sorted(glob.glob(SDK + '/ndk/27.*')) or sorted(glob.glob(SDK + '/ndk/*')) or ['?'])[-1]
WORK = env('WORK', PORT + '/build-android')
SDL = env('SDL2_SRC', WORK + '/SDL2')
JDK = env('JDK') or (sorted(glob.glob('C:/Program Files/Eclipse Adoptium/jdk-17*')) or [env('JAVA_HOME', '?')])[-1]
GAME = env('GAME', PORT)
OUT = env('OUT', '%s/FXFighterTurbo%s.apk' % (WORK, '-nodata' if NODATA else ''))
BT = (sorted(glob.glob(SDK + '/build-tools/3*')) or ['?'])[-1]
JAR = (sorted(glob.glob(SDK + '/platforms/android-3*/android.jar')) or ['?'])[0]
for what, p in (('the Android SDK build-tools', BT), ('an Android platform', JAR), ('the NDK', NDK), ('the SDL2 sources', SDL + '/CMakeLists.txt'),
                ('the JDK', f'{JDK}/bin/javac{EXE}')):
    if not os.path.exists(p): sys.exit(f'{what} not found ({p}); see the top of android/build.py')
if not NODATA and not os.path.exists(GAME + '/FIGHT.PAC'): sys.exit(f'FIGHT.PAC not found in {GAME}; set GAME, or use --nodata')
os.environ['JAVA_HOME'] = JDK
os.environ['PATH'] = os.pathsep.join([JDK + '/bin', os.environ['PATH']])


def run(*a):
    subprocess.check_call([str(x) for x in a])


# ---- native code
libs = []
for abi in ('arm64-v8a', 'armeabi-v7a'):
    b = f'{WORK}/native/{abi}'
    if not os.path.exists(b + '/build.ninja'):
        run('cmake', '-S', PORT, '-B', b, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
            f'-DCMAKE_TOOLCHAIN_FILE={NDK}/build/cmake/android.toolchain.cmake', f'-DANDROID_ABI={abi}',
            '-DANDROID_PLATFORM=android-23', '-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON',
            '-DCMAKE_POLICY_VERSION_MINIMUM=3.5', f'-DSDL2_SRC={SDL}')
    run('cmake', '--build', b)
    for so in (b + '/libmain.so', b + '/sdl2/libSDL2.so', b + '/libimport.so'):
        if not os.path.exists(so): so = b + '/' + os.path.basename(so)
        dst = f'{WORK}/native/{abi}-stripped/{os.path.basename(so)}'
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        run(glob.glob(f'{NDK}/toolchains/llvm/prebuilt/*/bin/llvm-strip{EXE}')[0], '--strip-unneeded', '-o', dst, so)
        libs.append((dst, f'lib/{abi}/{os.path.basename(so)}'))

# ---- Java, resources
W = WORK + '/apk'
shutil.rmtree(W, ignore_errors=True)
os.makedirs(W + '/classes')
os.makedirs(W + '/gen')
# the icon: the port's own drawing (tools/make_art.py writes art/android/res), laid over the resources of the repository
shutil.copytree(A + '/app/res', W + '/res')
shutil.copytree(PORT + '/art/android/res', W + '/res', dirs_exist_ok=True)
run(BT + '/aapt2' + EXE, 'compile', '--dir', W + '/res', '-o', W + '/res.zip')
run(BT + '/aapt2' + EXE, 'link', '-I', JAR, '--manifest', A + '/app/AndroidManifest.xml', '--java', W + '/gen',
    '--version-code', str(VC), '--version-name', VER, '-o', W + '/base.apk', W + '/res.zip')
java = [f for d in (SDL + '/android-project/app/src/main/java', A + '/app/java', W + '/gen')
        for f in glob.glob(d + '/**/*.java', recursive=True)]
run(f'{JDK}/bin/javac{EXE}', '-nowarn', '-encoding', 'UTF-8', '-source', '8', '-target', '8', '-Xlint:-options', '-bootclasspath',
    JAR, '-classpath', JAR + os.pathsep + BT + '/core-lambda-stubs.jar', '-d', W + '/classes', *java)
run(f'{JDK}/bin/jar{EXE}', 'cf', W + '/app.jar', '-C', W + '/classes', '.')
run(BT + '/d8' + BAT, '--release', '--min-api', '24', '--lib', JAR, '--output', W, W + '/app.jar')

# ---- the package (files.txt: size<TAB>name; the launcher copies these out at the first start)
with zipfile.ZipFile(W + '/base.apk', 'a', zipfile.ZIP_DEFLATED) as z:
    z.write(W + '/classes.dex', 'classes.dex')
    for src, name in libs: z.write(src, name)
    z.write(SDL + '/LICENSE.txt', 'assets/SDL2-LICENSE.txt')
    # the languages (the launcher copies them to files/lang, where the game reads them too), the templates for translators, the manual
    for p in glob.glob(PORT + '/lang/**/*.txt', recursive=True):
        z.write(p, 'assets/lang/' + os.path.relpath(p, PORT + '/lang').replace(os.sep, '/'))
    os.makedirs(W + '/tpl', exist_ok=True)
    run(sys.executable, '-I', PORT + '/tools/lang_templates.py', W + '/tpl')
    for n in ('lang_template.txt', 'lang_template_game.txt'): z.write(W + '/tpl/' + n, 'assets/' + n)
    z.write(PORT + '/docs/manual.html', 'assets/manual.html')
    for n in ('launcher_scene.bmp', 'launcher_logo.bmp'):   # the launcher's pictures: own drawings (tools/make_art.py), in both builds
        z.write(PORT + '/art/' + n, 'assets/data/' + n)
    if not NODATA:
        names = [(GAME + '/FIGHT.PAC', 'FIGHT.PAC'), (GAME + '/FIGHT.EXE', 'FIGHT.EXE')]
        names += [(p, 'music/' + os.path.basename(p).lower()) for e in ('ogg', 'mp3') for p in glob.glob(f'{GAME}/music/track*.{e}')]
        names += [(p, 'video/' + os.path.basename(p).lower()) for e in ('brp', 'clt', 'pal') for p in glob.glob(f'{GAME}/video/*.{e}')]
        for p, n in names: z.write(p, 'assets/game/' + n, zipfile.ZIP_STORED if n[-3:] in ('ogg', 'mp3') else zipfile.ZIP_DEFLATED)
        z.writestr('assets/files.txt', ''.join(f'{os.path.getsize(p)}\t{n}\n' for p, n in names))
os.makedirs(os.path.dirname(os.path.abspath(OUT)), exist_ok=True)
key = os.path.expanduser('~/.android/debug.keystore')
if not os.path.exists(key):
    os.makedirs(os.path.dirname(key), exist_ok=True)
    run(f'{JDK}/bin/keytool{EXE}', '-genkeypair', '-keystore', key, '-storepass', 'android', '-keypass', 'android', '-alias', 'androiddebugkey',
        '-keyalg', 'RSA', '-keysize', '2048', '-validity', '10000', '-dname', 'CN=Android Debug,O=Android,C=US')
run(BT + '/zipalign' + EXE, '-f', '-P', '16', '4', W + '/base.apk', W + '/aligned.apk')
run(BT + '/apksigner' + BAT, 'sign', '--ks', key, '--ks-pass', 'pass:android', '--v4-signing-enabled', 'false', '--out', OUT, W + '/aligned.apk')
print(OUT, os.path.getsize(OUT), 'bytes')
