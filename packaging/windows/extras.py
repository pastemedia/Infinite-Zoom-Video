"""Pinned build inputs for local inference and NVIDIA encoding."""
import hashlib
import os
from pathlib import Path
import shutil
import struct
import subprocess
import zipfile

import cabarchive

base = Path(os.environ['base'])
out = base/'extras'
licenses = out/'licenses'
licenses.mkdir(parents=True, exist_ok=True)


def fetch(name, digest, url):
    path = base/name
    if not path.exists():
        subprocess.run(['curl', '-fsSL', '--retry', '3', '-o', str(path)+'.part', url], check=True)
        Path(str(path)+'.part').replace(path)
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise RuntimeError('Unexpected digest for '+name)
    return path


nv = fetch('nv.tar.gz', 'dbeaec433d93b850714760282f1d0992b1254fc3b5a6cb7d76fc1340a1e47563',
           'https://codeload.github.com/FFmpeg/nv-codec-headers/tar.gz/refs/tags/n12.2.72.0')
subprocess.run(['tar', 'xf', nv, '-C', base], check=True)
headers = base/'nv-codec-headers-n12.2.72.0'
subprocess.run(['make', '-C', headers, 'PREFIX='+os.environ['win'], 'install'], check=True)
notice = (headers/'include/ffnvcodec/nvEncodeAPI.h').read_text().split('*/')[0]
(licenses/'NVIDIA.txt').write_text(notice+'*/\n')
fetch('depth.onnx', 'fcf51f1b230362b28690bb9d1809bf0431f29cad20534e3f589bd7285547f20d',
      'https://huggingface.co/onnx-community/depth-anything-v2-small/resolve/main/onnx/model_quantized.onnx')
shutil.copyfile('/usr/share/common-licenses/Apache-2.0', licenses/'Depth-Anything-Apache.txt')
ort = fetch('ort.zip', '9c32108e9a1c78b090a95c2a219f244dd5f067d4caf68fb0f967103f3f20839c',
            'https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/1.20.1/microsoft.ml.onnxruntime.1.20.1.nupkg')
with zipfile.ZipFile(ort) as archive:
    (out/'onnxruntime.dll').write_bytes(archive.read('runtimes/win-x64/native/onnxruntime.dll'))
    for name in ['LICENSE', 'ThirdPartyNotices.txt']:
        (licenses/('ONNX-'+name)).write_bytes(archive.read(name))

vc = fetch('vc.exe', 'cc0ff0eb1dc3f5188ae6300faef32bf5beeba4bdd6e8e445a9184072096b713b',
           'https://download.visualstudio.microsoft.com/download/pr/ced55bd0-7b56-4221-832d-ba87f2f40e8c/CC0FF0EB1DC3F5188AE6300FAEF32BF5BEEBA4BDD6E8E445A9184072096B713B/VC_redist.x64.exe')


def cab(buf):
    return cabarchive.CabArchive(buf[:struct.unpack_from('<I', buf, 8)[0]])


runtime = cab(cab(vc.read_bytes()[686152:])['a12'].buf)
for name in ['msvcp140', 'msvcp140_1', 'vcruntime140', 'vcruntime140_1']:
    (out/(name+'.dll')).write_bytes(runtime[name+'.dll_amd64'].buf)
