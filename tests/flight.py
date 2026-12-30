"""Exercise the spatial renderer, 60 fps, 8K and the offline AI workflows."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import struct

exe = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as folder:
    root = Path(folder)
    src = root / 'test.ozm'
    shutil.copytree('examples/Endless.ozm', src)
    manifest = src / 'project.json'
    data = json.loads(manifest.read_text())
    data.update(width=320, height=180, fps=60, seconds=1, schemaVersion=21)
    route = data['routes'][data['active']]
    data['routes']['Twin'] = route[::-1]
    data['secondRoute'] = 'Twin'
    route[0]['flight'] = dict(eye=[[220, .5, -.2, .2], [750, -.4, .5, .4]],
                              aim=[[500, .05, -.2, .3]],
                              effects=[.15, .22, .2, .1, .2, .3, .4, .5, .6, .4, .8])
    route[0]['rig'] = [0, 0, .5, 0, 0, .45, .25, .8, .75, .1, 0, 0, 0]
    manifest.write_text(json.dumps(data))

    def run(cmd, out, *args, project=src):
        result = subprocess.run([exe, cmd, '--project', project, '--out', root/out, *args],
                                text=True, capture_output=True, timeout=240)
        assert result.returncode == 0, result.stderr
        return root/out

    run('package', 'twin.ozmp')
    copy = run('unpack', 'copy.ozm', project=root/'twin.ozmp')
    loaded = json.loads((copy/'project.json').read_text())
    assert loaded['secondRoute'] == 'Twin' and loaded['fps'] == 60
    assert loaded['routes'][data['active']][0]['flight'] == route[0]['flight']
    frames = run('render', 'frames', '--preset', 'png-sequence', project=copy)
    assert len(list(frames.glob('*.png'))) == 60
    run('depth', 'planes.ozmp', '--planes')
    layers = run('unpack', 'planes.ozm', project=root/'planes.ozmp')
    state = json.loads((layers/'project.json').read_text())
    name = state['routes'][state['active']][0]['scene']
    assert len(next(s for s in state['scenes'] if s['id'] == name)['overlays']) == 2
    run('depth', 'clean.ozmp', '--remove')
    run("expand", "bridge.ozmp", "--bridge")
    bridge = run("unpack", "bridge.ozm", project=root/"bridge.ozmp")
    result = json.loads((bridge/"project.json").read_text())
    chain = result["routes"][result["active"]]
    assert len(chain) == len(route)+1
    assert abs(chain[0]["scale"] * chain[1]["scale"] - route[0]["scale"]) < 1e-8
    print('PASS: 60 fps dual camera, 3D paths, atmospheric effects, three planes and removal', flush=True)
    if '--8k' in sys.argv:
        data.update(fps=24)
        data.pop('secondRoute')
        route[0].pop('flight')
        route[0].pop('rig')
        manifest.write_text(json.dumps(data))
        folder = run('render', 'eight', '--preset', '8k-png')
        files = list(folder.glob('*.png'))
        assert len(files) == 24
        for file in files:
            with file.open('rb') as f:
                assert struct.unpack('>II', f.read(24)[16:24]) == (7680, 4320)
        print('PASS: 24 frames at 7680 × 4320')
