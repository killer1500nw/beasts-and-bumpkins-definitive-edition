"""The release: python tools/package.py [build/bumpkins.exe], the Windows zip, or
python tools/package.py linux [build/linux/bumpkins.small], the Linux .tar.gz.
The program holds code translated from the game: see NOTICE.md."""
import io, json, os, re, sys, tarfile, zipfile
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(root)
args = sys.argv[1:]
linux = args[:1] == ['linux']
if linux: args = args[1:]
exe = args[0] if args else 'build/linux/bumpkins.small' if linux else 'build/bumpkins.exe'
c = open('CMakeLists.txt').read()
version = re.search(r'VERSION ([\d.]+) LANGUAGES', c)[1] + re.search(r'BB_VERSION "\$\{PROJECT_VERSION\}([^"]*)"', c)[1]
data = open(exe, 'rb').read()
if version.encode() not in data: sys.exit(f'{exe} is not version {version}: build it again')
json.load(open('recomplauncher.json', encoding='utf-8'))
os.makedirs('release', exist_ok=True)
texts = ('README.md', 'LICENSE', 'NOTICE.md', 'THIRD_PARTY.md', 'CHANGELOG.md')
if linux:
    top = 'BeastsAndBumpkins'
    out = f'release/BeastsAndBumpkins-DefinitiveEdition-v{version}-Linux-SteamDeck.tar.gz'
    with tarfile.open(out, 'w:gz', compresslevel=9) as t:
        for f, name in [(exe, 'bumpkins')] + [(x, x) for x in ('recomplauncher.json',) + texts]:
            b = open(f, 'rb').read()
            if name != 'bumpkins': b = b.replace(b'\r\n', b'\n')
            i = tarfile.TarInfo(top + '/' + name); i.size = len(b); i.mode = 0o755 if name == 'bumpkins' else 0o644; i.mtime = int(os.path.getmtime(f))
            t.addfile(i, io.BytesIO(b))
    print(out, os.path.getsize(out)); sys.exit()
out = f'release/BeastsAndBumpkins-DefinitiveEdition-v{version}-Windows-x86.zip'
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    z.write(exe, 'bumpkins.exe')
    for f in ('recomplauncher.json',) + texts: z.write(f)
print(out, os.path.getsize(out))
