# makes "pixel inferno.apk". usage: python tools/build_android.py [--test]
# needs the folder C:\Users\<you>\android_tools (java, the android sdk + ndk, the raylib 5.5 source). another place: set PIXEL_ANDROID
# --test --real: the same, but with the real server
# --test: also for the pretend phone, readable by adb, and it talks to a pretend server on 127.0.0.1:8123 (never give this one to players)
import os, sys, glob, shutil, subprocess, zipfile, secrets
from concurrent.futures import ThreadPoolExecutor
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); TOOLS = os.environ.get('PIXEL_ANDROID', os.path.expanduser('~/android_tools')); TEST = '--test' in sys.argv
VERSION = 9; NAME = '1.7 beta'                       # make VERSION one bigger for every new apk that you give to people
MIN, TARGET = 26, 34                                  # android 8 and newer
one = lambda p: sorted(glob.glob(os.path.join(TOOLS, p)))[-1]
JDK, NDK, BT, JAR = one('jdk/jdk*'), one('sdk/ndk/*'), one('sdk/build-tools/*'), one('sdk/platforms/android-*/android.jar')
LLVM = os.path.join(NDK, 'toolchains/llvm/prebuilt/windows-x86_64/bin'); GLUE = os.path.join(NDK, 'sources/android/native_app_glue')
OUT = os.path.join(TOOLS, 'build_test' if TEST else 'build'); shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT)
ENV = dict(os.environ, JAVA_HOME=JDK, PATH=os.path.join(JDK, 'bin') + os.pathsep + os.environ['PATH'])
def run(*a):
    p = subprocess.run([str(x) for x in a], env=ENV, capture_output=True, text=True, errors='replace')
    if p.returncode: print(p.stdout[-3000:], p.stderr[-6000:]); sys.exit('build failed: ' + os.path.basename(str(a[0])))
    return p.stdout

# ---- raylib, with a few changes for this game
SRC = os.path.join(OUT, 'raylib'); shutil.copytree(one('raylib_src/raylib-5.5/src'), SRC); F = os.path.join(SRC, 'platforms/rcore_android.c'); s = open(F, encoding='utf-8').read()
def change(a, b):
    global s
    if s.count(a) != 1: sys.exit('raylib is different here: ' + a)
    s = s.replace(a, b)
change('EGL_CONTEXT_CLIENT_VERSION, 2,', 'EGL_CONTEXT_CLIENT_VERSION, 3,')                       # the shaders need opengl es 3
change('extern int main(int argc, char *argv[]);', 'extern int main(int argc, char *argv[]);\nvoid (*phonePause)(int what) = 0;')
change('CORE.Window.display.height = ANativeWindow_getHeight(platform.app->window);', '''CORE.Window.display.height = ANativeWindow_getHeight(platform.app->window);
                    if (CORE.Window.display.width < CORE.Window.display.height){ int t = CORE.Window.display.width; CORE.Window.display.width = CORE.Window.display.height; CORE.Window.display.height = t; } // always lying on its side
                    { float k = CORE.Window.display.height > 1080 ? 1080.0f/CORE.Window.display.height : 1.0f; CORE.Window.screen.width = (int)(CORE.Window.display.width*k); CORE.Window.screen.height = (int)(CORE.Window.display.height*k); } // very sharp screens: draw a bit smaller, the phone makes it bigger''')
change('    SetupFramebuffer(CORE.Window.display.width, CORE.Window.display.height);\n', '    CORE.Window.render.width = CORE.Window.screen.width; CORE.Window.render.height = CORE.Window.screen.height; CORE.Window.renderOffset.x = CORE.Window.renderOffset.y = 0; CORE.Window.screenScale = MatrixIdentity();\n')
change('            platform.appEnabled = true;\n', '            platform.appEnabled = true; if (phonePause) phonePause(0);\n')
change('            platform.appEnabled = false;\n', '            platform.appEnabled = false; if (phonePause) phonePause(1);\n')
change('            CORE.Window.shouldClose = true;\n', '            CORE.Window.shouldClose = true; platform.appEnabled = true; // else it waits forever and android thinks the game is broken\n')
change('        case APP_CMD_PAUSE: break;', '        case APP_CMD_PAUSE: if (phonePause) phonePause(2); break;')
open(F, 'w', encoding='utf-8').write(s)

# ---- c and c++
ABIS = {'arm64-v8a': 'aarch64-linux-android'}
if TEST: ABIS['x86_64'] = 'x86_64-linux-android'
def compile_abi(abi, triple):
    o = os.path.join(OUT, 'obj_' + abi); os.makedirs(o); lib = os.path.join(OUT, 'lib', abi); os.makedirs(lib); T = f'--target={triple}{MIN}'; base = [T, '-O2', '-ffile-prefix-map=' + OUT + '=.', '-ffile-prefix-map=' + ROOT + '=.', '-fPIC', '-w', '-DPLATFORM_ANDROID', '-I' + SRC, '-I' + GLUE, '-ffunction-sections', '-fdata-sections']
    jobs = [(os.path.join(SRC, f + '.c'), f) for f in ('rcore', 'rshapes', 'rtextures', 'rtext', 'raudio', 'utils')] + [(os.path.join(GLUE, 'android_native_app_glue.c'), 'glue')]
    cmds = [[os.path.join(LLVM, 'clang.exe'), *base, '-std=gnu99', '-DGRAPHICS_API_OPENGL_ES3', '-DglDrawBuffersEXT=glDrawBuffers', '-D_GNU_SOURCE', '-I' + os.path.join(SRC, 'external/glfw/include'), '-c', c, '-o', os.path.join(o, n + '.o')] for c, n in jobs]
    cpp = [(os.path.join(ROOT, 'src/main.cpp'), 'main'), (os.path.join(ROOT, 'android/phone.cpp'), 'phone')]; extra = ['-DONLINE_URL="http://127.0.0.1:8123"', '-DONLINE_KEY="sb_publishable_test"'] if TEST and '--real' not in sys.argv else []
    cmds += [[os.path.join(LLVM, 'clang++.exe'), *base, '-std=c++17', *extra, '-I' + os.path.join(ROOT, 'raylib/include'), '-c', c, '-o', os.path.join(o, n + '.o')] for c, n in cpp]
    with ThreadPoolExecutor(4) as ex: list(ex.map(lambda c: run(*c), cmds))
    so = os.path.join(lib, 'libpixelinferno.so'); run(os.path.join(LLVM, 'clang++.exe'), T, '-shared', '-static-libstdc++', '-Wl,-soname,libpixelinferno.so', '-Wl,--no-undefined', '-Wl,--gc-sections', '-Wl,-z,max-page-size=16384', '-u', 'ANativeActivity_onCreate', *glob.glob(o + '/*.o'), '-o', so, '-llog', '-landroid', '-lEGL', '-lGLESv3', '-lOpenSLES', '-lm', '-ldl')
    run(os.path.join(LLVM, 'llvm-strip.exe'), '--strip-unneeded', so)
for a in ABIS.items(): compile_abi(*a)

# ---- java
cls = os.path.join(OUT, 'classes'); os.makedirs(cls); run(os.path.join(JDK, 'bin/javac.exe'), '-nowarn', '--release', '11', '-classpath', JAR, '-d', cls, os.path.join(ROOT, 'android/Game.java'))
java = os.path.join(JDK, 'bin/java.exe'); run(java, '-cp', os.path.join(BT, 'lib/d8.jar'), 'com.android.tools.r8.D8', '--release', '--lib', JAR, '--min-api', MIN, '--output', OUT, *glob.glob(cls + '/**/*.class', recursive=True))

# ---- icon, manifest, one big file
from PIL import Image
res = os.path.join(OUT, 'res'); im = Image.open(os.path.join(ROOT, 'assets/icon.png')).convert('RGBA')
for d, n in (('mdpi', 48), ('hdpi', 72), ('xhdpi', 96), ('xxhdpi', 144), ('xxxhdpi', 192)):
    p = os.path.join(res, 'mipmap-' + d); os.makedirs(p); im.resize((n, n), Image.LANCZOS).save(os.path.join(p, 'icon.png')); q = os.path.join(res, 'drawable-' + d); os.makedirs(q)
    big = n*108//48; f = Image.new('RGBA', (big, big), (0, 0, 0, 0)); z = int(big*0.60); f.alpha_composite(im.resize((z, z), Image.LANCZOS), ((big-z)//2, (big-z)//2)); f.save(os.path.join(q, 'front.png'))
p = os.path.join(res, 'mipmap-anydpi-v26'); os.makedirs(p); open(os.path.join(p, 'icon.xml'), 'w').write('<?xml version="1.0" encoding="utf-8"?><adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android"><background android:drawable="@color/back"/><foreground android:drawable="@drawable/front"/></adaptive-icon>')
p = os.path.join(res, 'values'); os.makedirs(p); open(os.path.join(p, 'colors.xml'), 'w').write('<?xml version="1.0" encoding="utf-8"?><resources><color name="back">#1a0b0a</color></resources>')
man = open(os.path.join(ROOT, 'android/AndroidManifest.xml'), encoding='utf-8').read()
if TEST: man = man.replace('<application ', '<application android:debuggable="true" android:usesCleartextTraffic="true" ')
M = os.path.join(OUT, 'AndroidManifest.xml'); open(M, 'w', encoding='utf-8').write(man); aapt = os.path.join(BT, 'aapt2.exe'); base = os.path.join(OUT, 'base.apk')
run(aapt, 'compile', '--dir', res, '-o', os.path.join(OUT, 'res.zip')); run(aapt, 'link', '-o', base, '-I', JAR, '--manifest', M, '--min-sdk-version', MIN, '--target-sdk-version', TARGET, '--version-code', VERSION, '--version-name', NAME, os.path.join(OUT, 'res.zip'))
with zipfile.ZipFile(base, 'a') as z:
    z.write(os.path.join(OUT, 'classes.dex'), 'classes.dex', zipfile.ZIP_DEFLATED)
    for a in ABIS: z.write(os.path.join(OUT, 'lib', a, 'libpixelinferno.so'), f'lib/{a}/libpixelinferno.so', zipfile.ZIP_STORED)
flat = os.path.join(OUT, 'flat.apk'); run(os.path.join(BT, 'zipalign.exe'), '-f', '-P', '16', '4', base, flat)

# ---- signature. android only installs an update if it has the same signature, so this key must never get lost and never be given away
KEY = os.path.join(TOOLS, 'signing_key'); ks, pw = os.path.join(KEY, 'pixel_inferno.keystore'), os.path.join(KEY, 'password.txt')
if not os.path.exists(ks):
    os.makedirs(KEY, exist_ok=True); open(pw, 'w').write(secrets.token_hex(16))
    run(os.path.join(JDK, 'bin/keytool.exe'), '-genkeypair', '-keystore', ks, '-storetype', 'PKCS12', '-storepass:file', pw, '-alias', 'game', '-keyalg', 'RSA', '-keysize', '4096', '-validity', '20000', '-dname', 'CN=pixel inferno')
apk = os.path.join(OUT, 'test.apk') if TEST else os.path.join(ROOT, 'pixel inferno.apk'); signer = [java, '-jar', os.path.join(BT, 'lib/apksigner.jar')]
run(*signer, 'sign', '--ks', ks, '--ks-pass', 'file:' + pw, '--out', apk, flat); run(*signer, 'verify', apk)
if os.path.exists(apk + '.idsig'): os.remove(apk + '.idsig')
print('built:', apk, f'{os.path.getsize(apk)/1e6:.1f} MB')
