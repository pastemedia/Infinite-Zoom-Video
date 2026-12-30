"""Offline clip integration, package round trips and temporal sampling."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def fixture(folder, clip):
    shutil.copytree('examples/Window.ozm', folder)
    path = folder / ('layer' + clip.suffix)
    shutil.copyfile(clip, path)
    manifest = folder / 'project.json'
    data = json.loads(manifest.read_text())
    data.update(schemaVersion=7, seconds=1, fps=24, width=384, height=216, shutter=180,
                video=dict(uri=path.name, sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
                           first=4, last=18, trim=.125, x=.5, y=.5, scale=.5, opacity=1))
    manifest.write_text(json.dumps(data))
    return data


def run(*args, code=0):
    result = subprocess.run([exe, *args], capture_output=True, timeout=120)
    assert result.returncode == code, (args, result.returncode, result.stderr[-500:])
    return result.stdout


if __name__ == '__main__':
    exe = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as td:
        root = Path(td)
        def frames(folder, name, *extra):
            dest = root / name
            run('render', '--project', folder, '--preset', 'png-sequence', '--out', dest, *extra)
            files = sorted(dest.glob('*.png'))
            assert len(files) == 24
            return [p.read_bytes() for p in files]
        for ext, encoder in [('mp4', 'libx264'), ('webm', 'libvpx-vp9')]:
            source = root / ('source.' + ext)
            subprocess.run(['ffmpeg', '-v', 'error', '-f', 'lavfi', '-i',
                            'testsrc2=size=192x108:rate=24:duration=1', '-c:v', encoder, source], check=True)
            folder = root / (ext + '.ozm')
            data = fixture(folder, source)
            package = root / (ext + '.ozmp')
            restored = root / ('restored-' + ext)
            run('package', '--project', folder, '--out', package)
            run('unpack', '--project', package, '--out', restored)
            run('validate', '--project', restored)
            result = frames(restored, 'clip-' + ext)
            manifest = folder / 'project.json'
            data['schemaVersion'] = 6
            manifest.write_text(json.dumps(data))
            run('validate', '--project', folder, code=2)
            data['schemaVersion'] = 7
            data['video']['last'] = 24
            data['video']['trim'] = .5
            manifest.write_text(json.dumps(data))
            run('validate', '--project', folder, code=3)
            del data['video']
            manifest.write_text(json.dumps(data))
            background = frames(folder, 'blur-' + ext)
            assert [a != b for a,b in zip(result,background)] == [4 <= i < 18 for i in range(24)]
            data['shutter'] = 0
            manifest.write_text(json.dumps(data))
            sharp = frames(folder, 'sharp-' + ext)
            assert sharp[6] != background[6]
            next(restored.glob('*.' + ext)).unlink()
            run('validate', '--project', restored, code=3)
    print('PASS: H.264 and VP9 layers, trim, timing, blur, package, missing asset and schema rejection')
