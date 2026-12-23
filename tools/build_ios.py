# makes "pixel inferno.ipa". this runs on a mac (a mac at github, see tools/send_ios.py): python3 tools/build_ios.py [--test]
# --test: an app for the pretend iphone (simulator). it can play alone (PIXEL_TAPS) and talks to a pretend server on 127.0.0.1:8123
import os, sys, glob, shutil, subprocess, plistlib, urllib.request, hashlib, tarfile
from concurrent.futures import ThreadPoolExecutor
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); TEST = '--test' in sys.argv; OUT = os.path.join(ROOT, 'build_ios', 'test' if TEST else 'phone'); shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT)
VERSION = 1; NAME = '1.0'; MIN = '14.0'               # make VERSION one bigger for every new ipa that you give to people
SDK = 'iphonesimulator' if TEST else 'iphoneos'; TARGET = f'arm64-apple-ios{MIN}' + ('-simulator' if TEST else '')
def run(*a, **k):
    p = subprocess.run([str(x) for x in a], capture_output=True, text=True, errors='replace', **k)
    if p.returncode: print(p.stdout[-3000:], p.stderr[-8000:]); sys.exit('build failed: ' + ' '.join(map(str, a))[:200])
    return p.stdout.strip()
ROOTSDK = run('xcrun', '--sdk', SDK, '--show-sdk-path')

# ---- raylib and sdl (sdl knows how to open a window on an iphone)
def get(url, folder, sha):
    f = os.path.join(OUT, 'x.tar.gz'); urllib.request.urlretrieve(url, f); h = hashlib.sha256(open(f, 'rb').read()).hexdigest(); print(folder, h)
    if sha and h != sha: sys.exit('this download is not the right one: ' + url)
    tarfile.open(f).extractall(OUT, filter='data'); return os.path.join(OUT, folder)
RAY = os.path.join(get('https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz', 'raylib-5.5', 'aea98ecf5bc5c5e0b789a76de0083a21a70457050ea4cc2aec7566935f5e258e'), 'src')
SDL = get('https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz', 'SDL2-2.32.10', '5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165')
def patch(path, *pairs):
    s = open(path, encoding='utf-8').read()
    for a, b, n in pairs:
        if s.count(a) != n: sys.exit(f'{path} is different here ({s.count(a)}): {a}')
        s = s.replace(a, b)
    open(path, 'w', encoding='utf-8').write(s)
patch(SDL + '/src/video/uikit/SDL_uikitopengles.m', ('scale = data.uiwindow.screen.nativeScale;', 'scale = data.uiwindow.screen.nativeScale; { CGSize b = data.uiwindow.screen.bounds.size; CGFloat low = SDL_min(b.width, b.height)*scale; if (low > %d) scale *= %d/low; } /* very sharp screens: draw a bit smaller */' % ((400, 400) if TEST else (1080, 1080)), 1)) # the pretend iphone has no graphics chip and is very slow

FINGERS = r'''
#include <stdlib.h>
extern unsigned int iosScreen; extern volatile int iosAway; void iosReady(SDL_Window *w);
static struct { SDL_FingerID sdl; int id, age, up; Vector2 p; } fing[MAX_TOUCH_POINTS]; static int fingN = 0, fingId = 0;
static void iosFinger(SDL_FingerID sdl, float x, float y, int what) // 1 down, 2 move, 0 up
{
    Vector2 p = { x*CORE.Window.screen.width, y*CORE.Window.screen.height }; int k = 0; while ((k < fingN) && ((fing[k].sdl != sdl) || fing[k].up)) k++;
    if ((k == fingN) && (what == 1) && (fingN < MAX_TOUCH_POINTS)) { fing[k].sdl = sdl; fing[k].id = ++fingId; fing[k].age = 0; fing[k].up = 0; fing[k].p = p; fingN++; }
    else if (k < fingN) { fing[k].p = p; if (what == 0) fing[k].up = 1; }
}
static void iosFingersOut(void) // a very fast tap is seen for one picture too
{
    int n = 0; for (int k = 0; k < fingN; k++) if (!fing[k].up || (fing[k].age == 0)) { fing[n] = fing[k]; fing[n].age++; n++; }
    fingN = n; CORE.Input.Touch.pointCount = n;
    for (int k = 0; k < MAX_TOUCH_POINTS; k++) { CORE.Input.Touch.currentTouchState[k] = (k < n); if (k < n) { CORE.Input.Touch.pointId[k] = fing[k].id; CORE.Input.Touch.position[k] = fing[k].p; } }
}
#ifdef TEST_TAPS // "seconds x y x2 y2 length;" ... pretend fingers for the test
static void iosTaps(void)
{
    static struct { float t, x, y, x2, y2, len; int st; } q[64]; static int n = -1; static double t0 = 0;
    if (n < 0) { n = 0; t0 = GetTime(); const char *s = getenv("PIXEL_TAPS"); while (s && (n < 64) && (sscanf(s, "%f %f %f %f %f %f", &q[n].t, &q[n].x, &q[n].y, &q[n].x2, &q[n].y2, &q[n].len) == 6)) { q[n++].st = 0; s = strchr(s, ';'); if (s) s++; } }
    static int calm = 0; static float end = 0; float t = (float)(GetTime() - t0); calm++; for (int k = 0; k < n; k++) { if (q[k].st == 2) continue; if (q[k].st == 0) { if ((t < q[k].t) || (calm < 12) || (t < end + 4)) return; q[k].t = t; printf("tap %d at %.1f\n", k, t); fflush(stdout); } calm = 0; end = t; float f = (t - q[k].t)/q[k].len; // one after the other, with some pictures in between
        if (f > 1) f = 1; float g = f*3 > 1 ? 1 : f*3;
        iosFinger(1000 + k, q[k].x + (q[k].x2 - q[k].x)*g, q[k].y + (q[k].y2 - q[k].y)*g, q[k].st == 0 ? 1 : (f >= 1 ? 0 : 2)); q[k].st = (q[k].st == 0) ? 1 : (f >= 1 ? 2 : 1); return; }
}
#endif
static void iosFrame(void)
{
    while (iosAway) { SDL_PumpEvents(); SDL_Delay(30); } // the app is not on the screen: drawing is forbidden, so the game waits here
#ifdef TEST_TAPS
    iosTaps();
#endif
    iosFingersOut();
}

// Register all input events
void PollInputEvents(void)
'''
F = RAY + '/platforms/rcore_desktop_sdl.c'; SIZE = '{ int pw = 0, ph = 0; SDL_GL_GetDrawableSize(platform.window, &pw, &ph); %s }'
patch(F, ('\nvoid PollInputEvents(void)\n', FINGERS, 1),
    ('    // Init window\n#ifdef PLATFORM_DESKTOP_SDL3', '    // Init window\n    flags |= SDL_WINDOW_FULLSCREEN | SDL_WINDOW_BORDERLESS | SDL_WINDOW_ALLOW_HIGHDPI; { SDL_Rect r = { 0 }; SDL_GetDisplayBounds(0, &r); CORE.Window.screen.width = r.w; CORE.Window.screen.height = r.h; }\n    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8); SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8); SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8); SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);\n#ifdef PLATFORM_DESKTOP_SDL3', 1),
    ('        CORE.Window.ready = true;\n', '        CORE.Window.ready = true; iosReady(platform.window); ' + SIZE % 'CORE.Window.screen.width = pw; CORE.Window.screen.height = ph;' + '\n', 1),
    ('const int width = event.window.data1;\n                        const int height = event.window.data2;', 'int width = 0, height = 0; SDL_GL_GetDrawableSize(platform.window, &width, &height);', 1),
    ('UpdateTouchPointsSDL(event.tfinger);\n                touchAction = 1;', 'iosFinger(event.tfinger.fingerId, event.tfinger.x, event.tfinger.y, 1);\n                touchAction = 1;', 1),
    ('UpdateTouchPointsSDL(event.tfinger);\n                touchAction = 0;', 'iosFinger(event.tfinger.fingerId, event.tfinger.x, event.tfinger.y, 0);\n                touchAction = 0;', 1),
    ('UpdateTouchPointsSDL(event.tfinger);\n                touchAction = 2;', 'iosFinger(event.tfinger.fingerId, event.tfinger.x, event.tfinger.y, 2);\n                touchAction = 2;', 1),
    ('    unsigned int ms = SDL_GetTicks();    // Elapsed time in milliseconds since SDL_Init()\n    double time = (double)ms/1000;', '    static Uint64 t0 = 0; if (!t0) t0 = SDL_GetPerformanceCounter(); double time = (double)(SDL_GetPerformanceCounter() - t0)/SDL_GetPerformanceFrequency();', 1))
s = open(F, encoding='utf-8').read(); a = s.index('// Register all input events\nvoid PollInputEvents'); b = s.index('\n}\n', a); s = s[:b] + '\n    iosFrame();' + s[b:]; open(F, 'w', encoding='utf-8').write(s)
patch(RAY + '/rlgl.h', ('glBindFramebuffer(GL_FRAMEBUFFER, 0);', 'glBindFramebuffer(GL_FRAMEBUFFER, iosScreen);', 6),                       # on an iphone the screen is not picture number 0
    ('#include <GLES3/gl3.h>', 'extern unsigned int iosScreen;\n    #include <OpenGLES/ES3/gl.h>', 1), ('#include <GLES2/gl2ext.h>           // OpenGL ES 2.0 extensions library\n#elif', '#include <OpenGLES/ES2/glext.h>\n    #include "gl_names.h"\n#elif', 1))
names = {'GL_DEPTH_COMPONENT24_OES': 0x81A6, 'GL_DEPTH_COMPONENT32_OES': 0x81A7, 'GL_R32F_EXT': 0x822E, 'GL_RGB32F_EXT': 0x8815, 'GL_RGBA32F_EXT': 0x8814, 'GL_R16F_EXT': 0x822D, 'GL_RGB16F_EXT': 0x881B, 'GL_RGBA16F_EXT': 0x881A, **{f'GL_COLOR_ATTACHMENT{k}_EXT': 0x8CE0 + k for k in range(8)}}
open(RAY + '/gl_names.h', 'w').write(''.join(f'#ifndef {n}\n#define {n} {v:#x}\n#endif\n' for n, v in names.items()))
patch(RAY + '/raudio.c', ('    ma_context_config ctxConfig = ma_context_config_init();\n', '    ma_context_config ctxConfig = ma_context_config_init(); ctxConfig.coreaudio.sessionCategory = ma_ios_session_category_ambient; // quiet when the phone is on silent, other music can go on\n', 1),
    ('// Initialize audio device\nvoid InitAudioDevice(void)\n', 'void soundAgain(void) { if (AUDIO.System.isReady) { ma_device_stop(&AUDIO.System.device); ma_device_start(&AUDIO.System.device); } } // after a call ios does not start it again\n// Initialize audio device\nvoid InitAudioDevice(void)\n', 1))
PRE = os.path.join(OUT, 'sdl')
run('cmake', '-S', SDL, '-B', OUT + '/sdl_build', '-DCMAKE_SYSTEM_NAME=iOS', '-DCMAKE_OSX_SYSROOT=' + SDK, '-DCMAKE_OSX_ARCHITECTURES=arm64', '-DCMAKE_OSX_DEPLOYMENT_TARGET=' + MIN, '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_INSTALL_PREFIX=' + PRE,
    *('-DSDL_%s=OFF' % x for x in ('SHARED', 'TEST', 'TESTS', 'AUDIO', 'HAPTIC', 'SENSOR', 'HIDAPI', 'RENDER', 'METAL', 'VULKAN')), '-DSDL_STATIC=ON')
run('cmake', '--build', OUT + '/sdl_build', '--parallel', os.cpu_count()); run('cmake', '--install', OUT + '/sdl_build')

# ---- the game
APP = os.path.join(OUT, 'Payload', 'pixel inferno.app'); os.makedirs(APP); O = os.path.join(OUT, 'obj'); os.makedirs(O)
base = ['xcrun', '--sdk', SDK, 'clang', '-target', TARGET, '-isysroot', ROOTSDK, '-O2', '-w', '-DPLATFORM_IOS', '-DGLES_SILENCE_DEPRECATION', '-I' + RAY, '-I' + PRE + '/include/SDL2']
C = [*base, '-std=gnu99', '-DPLATFORM_DESKTOP_SDL', '-DGRAPHICS_API_OPENGL_ES3', '-DglDrawBuffersEXT=glDrawBuffers', *(['-DTEST_TAPS'] if TEST else [])]; CPP = [*base, '-std=c++17']
extra = ['-DTEST_TAPS', '-DONLINE_URL="http://127.0.0.1:8123"', '-DONLINE_KEY="sb_publishable_test"'] if TEST else []
jobs = [[*C, *(['-x', 'objective-c', '-fno-objc-arc'] if n == 'raudio' else []), '-c', f'{RAY}/{n}.c', '-o', f'{O}/{n}.o'] for n in ('rcore', 'rshapes', 'rtextures', 'rtext', 'raudio', 'utils')]
jobs += [[*CPP, *extra, '-Dmain=gameMain', '-c', ROOT + '/src/main.cpp', '-o', O + '/main.o'], [*CPP, *extra, '-fobjc-arc', '-c', ROOT + '/ios/phone.mm', '-o', O + '/phone.o']]
with ThreadPoolExecutor(4) as ex: list(ex.map(lambda j: run(*j), jobs))
fw = [x for f in ('UIKit', 'Foundation', 'CoreFoundation', 'CoreGraphics', 'QuartzCore', 'OpenGLES', 'AVFoundation', 'AudioToolbox', 'CoreAudio', 'GameController', 'CoreMotion', 'CoreVideo', 'Security') for x in ('-framework', f)]
rights = []
if TEST: plistlib.dump({'application-identifier': 'TEST.com.pixelinferno.game', 'keychain-access-groups': ['TEST.com.pixelinferno.game']}, open(OUT + '/rights.plist', 'wb')); rights = ['-Wl,-sectcreate,__TEXT,__entitlements,' + OUT + '/rights.plist'] # the simulator reads the rights (keychain) from here. on a real iphone they come with the signature
run('xcrun', '--sdk', SDK, 'clang++', '-target', TARGET, '-isysroot', ROOTSDK, *sorted(glob.glob(O + '/*.o')), PRE + '/lib/libSDL2.a', '-Wl,-dead_strip', *fw, *rights, '-weak_framework', 'CoreHaptics', '-o', APP + '/pixelinferno'); run('xcrun', 'strip', '-x', APP + '/pixelinferno')

# ---- icon, description, one file
ic = os.path.join(OUT, 'Assets.xcassets', 'AppIcon.appiconset'); os.makedirs(ic); shutil.copy(ROOT + '/ios/icon.png', ic + '/icon.png')
open(ic + '/Contents.json', 'w').write('{"images":[{"filename":"icon.png","idiom":"universal","platform":"ios","size":"1024x1024"}],"info":{"author":"xcode","version":1}}'); open(os.path.dirname(ic) + '/Contents.json', 'w').write('{"info":{"author":"xcode","version":1}}')
run('xcrun', 'actool', os.path.dirname(ic), '--compile', APP, '--platform', SDK, '--minimum-deployment-target', MIN, '--app-icon', 'AppIcon', '--target-device', 'iphone', '--target-device', 'ipad', '--output-partial-info-plist', OUT + '/icon.plist')
t = open(ROOT + '/ios/Info.plist', encoding='utf-8').read().replace('@VERSION@', str(VERSION)).replace('@NAME@', NAME).replace('@PLATFORM@', 'iPhoneSimulator' if TEST else 'iPhoneOS'); d = plistlib.loads(t.encode()); d.update(plistlib.load(open(OUT + '/icon.plist', 'rb')))
if TEST: d['NSAppTransportSecurity'] = {'NSAllowsArbitraryLoads': True}
plistlib.dump(d, open(APP + '/Info.plist', 'wb')); run('codesign', '--force', '--sign', '-', APP)     # no real signature: the program that puts it on the iphone signs it with your apple id
if TEST: print('built:', APP)
else:
    ipa = os.path.join(ROOT, 'pixel inferno.ipa')
    if os.path.exists(ipa): os.remove(ipa)
    run('zip', '-qry', ipa, 'Payload', cwd=OUT); print('built:', ipa, f'{os.path.getsize(ipa)/1e6:.1f} MB')
