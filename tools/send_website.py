# puts the folder website/ online: python tools/send_website.py   (github pages, branch gh-pages, https://nonnasbuffa.github.io/pixel-inferno)
# only this folder is sent, and only after a look for things that must stay private. needs git and gh (signed in)
import json, os, re, shutil, subprocess, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); FROM = os.path.join(ROOT, 'website'); BOX = os.path.expanduser('~/ios_tools/site')
def run(*a, cwd=ROOT, ok=False):
    p = subprocess.run(a, cwd=cwd, capture_output=True, text=True, encoding='utf-8', errors='replace')
    if p.returncode and not ok: sys.exit(f'{" ".join(a)[:200]}\n{p.stdout}\n{p.stderr}')
    return p.stdout.strip()
git = lambda *a: run('git', '-c', 'credential.helper=', '-c', 'credential.helper=!gh auth git-credential', '-c', 'core.autocrlf=false', *a, cwd=BOX)
user = os.path.basename(os.path.expanduser('~'))
for d, _, fs in os.walk(FROM):
    for f in fs:
        if re.search(rb'sb_secret_[a-z0-9]|service_role|PRIVATE KEY|@gmail|' + re.escape(user.encode()), open(os.path.join(d, f), 'rb').read(), re.I): sys.exit('something private is in ' + f)
me = json.loads(run('gh', 'api', 'user')); url = f'https://github.com/{me["login"]}/pixel-inferno.git'
if not os.path.exists(BOX + '/.git'): os.makedirs(BOX, exist_ok=True); git('init', '-b', 'gh-pages'); git('remote', 'add', 'origin', url)
for f in os.listdir(BOX):
    if f != '.git': q = os.path.join(BOX, f); shutil.rmtree(q) if os.path.isdir(q) else os.remove(q)
shutil.copytree(FROM, BOX, dirs_exist_ok=True); git('add', '-A')
git('-c', 'user.name=' + me['login'], '-c', f'user.email={me["id"]}+{me["login"]}@users.noreply.github.com', 'commit', '--allow-empty', '-m', 'the mods website\n\nCo-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>')
git('push', '-u', 'origin', 'gh-pages'); print('sent', len(git('ls-files').splitlines()), 'files')
