"""Exercise projection, portals, depth masks and packaging in the offline build."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    src = root / 'input.ozm'
    shutil.copytree('examples/Endless.ozm', src)
    manifest = src / 'project.json'
    data = json.loads(manifest.read_text())
    data.update(width=384, height=216, fps=24, seconds=2)
    data['endless']['cycles'] = 1
    steps = data['routes'][data['active']]

    def run(action, project, out, *args):
        subprocess.run([exe, action, '--project', project, '--out', root/out, *args],
                       stdout=subprocess.DEVNULL, check=True, timeout=150)

    def frames(project, name):
        run('render', project, name, '--preset', 'png-sequence')
        images = sorted((root / name).glob('*.png'))
        assert len(images) == 48
        return [p.read_bytes() for p in images]

    manifest.write_text(json.dumps(data))
    base = frames(src, 'base')
    data.update(schemaVersion=20)
    steps[0]['rig'] = [.2, -.25, .72, 0, 0, .5, .14, .35, 0, .65, .1, -.12, .35]
    steps[0]['keys'] = [[.5, .1, -.04, .4, 0, .3, 0, 0, 0, .2, 0, 0, 0]]
    manifest.write_text(json.dumps(data))
    projected = frames(src, 'projected')
    assert base[0] == projected[0] and base[5] != projected[5]
    steps[0]['portals'] = [[steps[-1]['scene'], .1, .1, .23]]
    manifest.write_text(json.dumps(data))
    run('package', src, 'camera.ozmp')
    run('unpack', root/'camera.ozmp', 'copy.ozm')
    assert frames(root/'copy.ozm', 'ported')[0] != base[0]
    run('depth', src, 'depth.png', '--map-only')
    run('depth', src, 'photo.ozmp', '--depth-map', root/'depth.png')
    run('unpack', root/'photo.ozmp', 'photo.ozm')
    restored = json.loads((root/'photo.ozm/project.json').read_text())
    assert restored['active'].startswith('Photo depth')
    assert restored['routes'][restored['active']][0]['rig'] == steps[0]['rig']
    print('PASS: 144 frames, projection, stable endpoints, portal package and depth map reuse')
