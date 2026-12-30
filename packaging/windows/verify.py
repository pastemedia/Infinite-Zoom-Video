"""Check PE imports, embedded cabinet and the integrity of all staged files."""
from pathlib import Path
import hashlib
import re
import subprocess
import tempfile

root = Path('build/win')
payload = root / 'payload'
installer, = root.glob('*.msi')
expected = {p.relative_to(payload): hashlib.sha256(p.read_bytes()).hexdigest()
            for p in payload.rglob('*') if p.is_file()}
windows = set('''advapi32 authz bcrypt comdlg32 d3d11 d3d12 d3d9 dwmapi dwrite dxgi
                 gdi32 opengl32 imm32 kernel32 mpr mscms netapi32 ntdll ole32 oleaut32 rpcrt4
                 setupapi shcore shell32 shlwapi user32 userenv usp10 uxtheme version
                 winmm ws2_32 wtsapi32 xmllite'''.split())
dlls = {p.name.lower() for p in payload.glob('*.dll')}
for name in ("DejaVuSans-Bold.ttf", "LICENSE.txt"):
    if expected.get(Path("fonts") / name) != hashlib.sha256((Path("assets/fonts") / name).read_bytes()).hexdigest():
        raise RuntimeError(f"Missing or changed caption font file: {name}")
if not any(name.startswith('libopenh264-') for name in dlls) or not (payload / 'licenses/openh264/LICENSE').is_file():
    raise RuntimeError('Missing bundled OpenH264 runtime or license')
# DLL names alone miss ABI mismatches between the compiler and the packaged runtime.
exports = {}
imports = []
for path in payload.rglob('*'):
    if path.suffix.lower() not in {'.dll', '.exe'}:
        continue
    pe = subprocess.check_output(['objdump', '-p', path], text=True, errors='replace')
    if 'pei-x86-64' not in pe:
        raise RuntimeError(f'Expected x64 PE: {path}')
    for lib in re.findall(r'DLL Name: (\S+)', pe.lower(), re.I):
        if lib in dlls or lib.startswith('api-ms-win-') or lib.removesuffix('.dll') in windows:
            continue
        raise RuntimeError(f'{path} needs unbundled library {lib}')
    if path.parent == payload and path.suffix.lower() == '.dll':
        exports[path.name.lower()] = set(re.findall(
            r'^\s*\[\s*\d+\]\s+(?:\+base\[\s*\d+\]\s+[\da-fA-F]+\s+)?(\S+)',
            pe.partition('[Ordinal/Name Pointer]')[2], re.M))
    if path.name == 'omegazoom.exe':
        for block in pe.split('DLL Name: ')[1:]:
            lib = block.split()[0].lower()
            if lib in dlls:
                names = set(re.findall(r'^\s*[\da-fA-F]+\s+(?:<none>\s+)?[\da-fA-F]+\s+(\S+)',
                                       block.split('\n\n')[0], re.M))
                if not names:
                    raise RuntimeError(f'Could not parse imports for {lib}')
                imports.append((lib, names))
if not imports:
    raise RuntimeError('No bundled editor imports detected')
for lib, names in imports:
    missing = names - exports[lib]
    if missing:
        raise RuntimeError(f'{lib} lacks editor imports: {sorted(missing)[:5]}')
print('PASS:', sum(len(names) for _, names in imports), 'editor imports resolved in bundled DLLs')
if 'Template: x64;' not in subprocess.check_output(['msiinfo','suminfo',installer], text=True):
    raise RuntimeError('Unexpected installer architecture')
with tempfile.TemporaryDirectory() as directory:
    subprocess.run(['msiextract', '-C', directory, installer], stdout=subprocess.DEVNULL, check=True)
    executable, = Path(directory).rglob('omegazoom.exe')
    actual = {p.relative_to(executable.parent): hashlib.sha256(p.read_bytes()).hexdigest()
              for p in executable.parent.rglob('*') if p.is_file()}
    if expected != actual:
        raise RuntimeError('MSI payload does not match the staging directory')
print('PASS:', len(expected), 'installed files,', len(dlls), 'runtime DLLs and plugin imports')
