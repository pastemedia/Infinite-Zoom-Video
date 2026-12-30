"""Assemble a fresh, offline UCRT64 deployment. Run from the repository root."""
from pathlib import Path
import hashlib
import os
import re
import shutil
import subprocess

sdk = Path(os.environ['win'])
ff = Path(os.environ['base']) / 'ffmpeg-7.1.2'
root = Path('build/win')
stage = root / 'payload'
stage.mkdir(parents=True, exist_ok=False)
plugins = sdk / 'share/qt6/plugins'
available = {f.name.lower(): f for f in (sdk/'bin').glob('*.dll')}
extras = ff.parent/"extras"
available.update({f.name.lower(): f for f in extras.glob("*.dll")})
used = set()
system = set()


def copy_binary(src, dest):
    if src.name.lower() in used:
        return
    used.add(src.name.lower())
    dest.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dest)
    pe = subprocess.check_output(['objdump', '-p', src], text=True, errors='replace')
    if 'pei-x86-64' not in pe:
        raise RuntimeError(f'Unexpected architecture: {src}')
    for lib in re.findall(r'DLL Name: (\S+)', pe):
        dep = available.get(lib.lower())
        if dep:
            copy_binary(dep, stage)
        else:
            system.add(lib.lower())


copy_binary(extras/"onnxruntime.dll", stage)
shutil.copy2("third_party/semantic/semantic.onnx", stage)
shutil.copy2(ff.parent/"depth.onnx", stage)
for file in (root/'omegazoom.exe', ff/'ffmpeg.exe', ff/'ffprobe.exe'):
    copy_binary(file, stage)
for plugin in ('platforms/qwindows.dll', 'platforms/qoffscreen.dll', 'imageformats/qjpeg.dll'):
    copy_binary(plugins/plugin, stage/Path(plugin).parent)
print('System imports:', *sorted(system))
(stage/'qt.conf').write_text('[Paths]\nPrefix=.\nPlugins=.\n')
shutil.copy2("docs/Handbook.html",stage)
(stage/"docs").mkdir()
shutil.copy2("docs/AUDIT-6.0.1.md", stage/"docs")
shutil.copytree("sdk",stage/"sdk",ignore=shutil.ignore_patterns("__pycache__"))
shutil.copytree('assets/fonts', stage/'fonts')
shutil.copytree('examples', stage/'examples', ignore=shutil.ignore_patterns('*.py'))
shutil.copytree(sdk/'share/licenses', stage/'licenses')
shutil.copytree(extras/"licenses", stage/"licenses", dirs_exist_ok=True)
shutil.copy2("third_party/semantic/LICENSE", stage/"licenses/TorchVision.txt")
(stage/'licenses/miniaudio').mkdir(exist_ok=True)
shutil.copy2('third_party/miniaudio/LICENSE', stage/'licenses/miniaudio/LICENSE')
shutil.copy2(next((sdk/'share/icu').glob('*/LICENSE')), stage/'licenses/ICU.txt')
shutil.copy2('packaging/windows/libvpx-LICENSE.txt', stage/'licenses')
shutil.copy2(ff/'COPYING.LGPLv2.1', stage/'licenses/FFmpeg-LGPL.txt')
for name in ('README.md', 'THIRD_PARTY.md', 'packaging/windows/NOTICE.txt'):
    shutil.copy2(name, stage)
(stage/'SHA256SUMS.txt').write_text(''.join(
    f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(stage).as_posix()}\n'
    for p in sorted(stage.rglob('*')) if p.is_file()))
