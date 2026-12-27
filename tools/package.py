"""The release zip: python tools/package.py [build/bumpkins.exe]
bumpkins.exe holds code translated from the game: see NOTICE.md."""
import json, os, re, sys, zipfile
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(root)
exe = sys.argv[1] if len(sys.argv) > 1 else 'build/bumpkins.exe'
c = open('CMakeLists.txt').read()
version = re.search(r'VERSION ([\d.]+) LANGUAGES', c)[1] + re.search(r'BB_VERSION "\$\{PROJECT_VERSION\}([^"]*)"', c)[1]
data = open(exe, 'rb').read()
if version.encode() not in data: sys.exit(f'{exe} is not version {version}: build it again')
json.load(open('recomplauncher.json', encoding='utf-8'))
os.makedirs('release', exist_ok=True)
out = f'release/BeastsAndBumpkins-DefinitiveEdition-v{version}-Windows-x86.zip'
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    z.write(exe, 'bumpkins.exe')
    for f in ('recomplauncher.json', 'README.md', 'LICENSE', 'NOTICE.md', 'THIRD_PARTY.md', 'CHANGELOG.md'): z.write(f)
print(out, os.path.getsize(out))
