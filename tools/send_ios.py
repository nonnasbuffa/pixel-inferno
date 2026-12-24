# makes the iphone version on a mac at github: python tools/send_ios.py
# it copies ONLY the files in SEND to the github project (the whole game, public, the owner's wish: everybody can read what is sent), waits, and brings "pixel inferno.ipa" back. needs git and gh (signed in)
import os, sys, shutil, subprocess, json, time
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); BOX = os.path.expanduser('~/ios_tools'); REPO = os.path.join(BOX, 'repo'); NAME = 'pixel-inferno'
SEND = ['README.md', 'src', 'launcher', 'mods', 'assets', 'android', 'ios', 'linux', 'supabase', 'raylib', 'tools', 'build.bat', 'build.sh', 'raylib.dll']   # the whole game, the owner's wish. never saves/, never keys
def run(*a, cwd=REPO, ok=False):
    p = subprocess.run(a, cwd=cwd, capture_output=True, text=True, encoding='utf-8', errors='replace')
    if p.returncode and not ok: sys.exit(f'{" ".join(a)[:200]}\n{p.stdout}\n{p.stderr}')
    return p.stdout.strip()
git = lambda *a, **k: run('git', '-c', 'credential.helper=', '-c', 'credential.helper=!gh auth git-credential', '-c', 'core.autocrlf=false', *a, **k)
me = json.loads(run('gh', 'api', 'user', cwd=ROOT)); FULL = f'{me["login"]}/{NAME}'; mail = f'{me["id"]}+{me["login"]}@users.noreply.github.com'   # not your real email
seen = run('gh', 'repo', 'view', FULL, '--json', 'isPrivate', '-q', '.isPrivate', cwd=ROOT, ok=True)
if not seen: run('gh', 'repo', 'create', FULL, '--private', '--description', 'pixel inferno, the iphone build', cwd=ROOT)
if not os.path.exists(REPO + '/.git'): os.makedirs(REPO, exist_ok=True); git('init', '-b', 'main'); git('remote', 'add', 'origin', f'https://github.com/{FULL}.git')
for f in os.listdir(REPO):
    if f != '.git': p = os.path.join(REPO, f); shutil.rmtree(p) if os.path.isdir(p) else os.remove(p)
for f in SEND:
    a, b = os.path.join(ROOT, f), os.path.join(REPO, f); os.makedirs(os.path.dirname(b), exist_ok=True); shutil.copytree(a, b, ignore=shutil.ignore_patterns('__pycache__', '*.pyc', 'on.txt', 'saves')) if os.path.isdir(a) else shutil.copy(a, b)
for f in os.listdir(REPO + '/mods'):   # only the guide. the mods that the owner uses stay on this pc
    if not f.endswith('.md'): q = os.path.join(REPO, 'mods', f); shutil.rmtree(q) if os.path.isdir(q) else os.remove(q)
os.makedirs(REPO + '/.github/workflows'); shutil.move(REPO + '/ios/build.yml', REPO + '/.github/workflows/build.yml'); shutil.move(REPO + '/linux/build.yml', REPO + '/.github/workflows/linux.yml')
git('add', '-A'); git('-c', 'user.name=' + me['login'], '-c', 'user.email=' + mail, 'commit', '--allow-empty', '-m', ('no build [skip ci]' if '--nobuild' in sys.argv else 'build the iphone version') + '\n\nCo-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>'); git('push', *(['-f', 'origin', 'HEAD:linux-test'] if '--linux' in sys.argv else ['-u', 'origin', 'main'])); sha = git('rev-parse', 'HEAD')
print('sent', len(git('ls-files').splitlines()), 'files to the github project', NAME)
if '--sendonly' in sys.argv or '--nobuild' in sys.argv or '--linux' in sys.argv: sys.exit()   # --linux: only a linux test on its own branch
R = None
while not R: time.sleep(4); R = json.loads(run('gh', 'run', 'list', '-R', FULL, '-w', 'iphone', '-c', sha, '--json', 'databaseId'))
R = str(R[0]['databaseId']); print('building, number', R, flush=True); last = None
while True:
    s = json.loads(run('gh', 'run', 'view', R, '-R', FULL, '--json', 'status,conclusion,jobs')); now = ', '.join(f'{j["name"]}: {j["conclusion"] or j["status"]}' for j in s['jobs'])
    if now != last: print(now, flush=True); last = now
    if s['status'] == 'completed': break
    time.sleep(10)
OUT = os.path.join(BOX, 'out'); shutil.rmtree(OUT, ignore_errors=True); run('gh', 'run', 'download', R, '-R', FULL, '-D', OUT, cwd=ROOT, ok=True)
if s['conclusion'] != 'success': print(run('gh', 'run', 'view', R, '-R', FULL, '--log-failed', cwd=ROOT, ok=True)[-7000:])
f = os.path.join(OUT, 'ipa', 'pixel inferno.ipa')
if os.path.exists(f): shutil.copy(f, ROOT); print('got: pixel inferno.ipa')
