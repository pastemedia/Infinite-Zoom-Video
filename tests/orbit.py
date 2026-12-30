"""Regression coverage for 6.0 planes, recipes, perspective bridges and offline codecs."""
from pathlib import Path
import json
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'sdk'))
from omega import Studio

studio = Studio(sys.argv[1])
with tempfile.TemporaryDirectory() as temp:
    root = Path(temp)
    source = root / 'Orbit.ozm'
    shutil.copytree('examples/Orbit.ozm', source)
    manifest = source / 'project.json'
    data = json.loads(manifest.read_text())
    data.update(seconds=1, width=384, height=216, fps=24)
    data['captions'][0].update(last=24)
    manifest.write_text(json.dumps(data))
    before = manifest.read_bytes()
    assert studio.inspect(source)['schemaVersion'] == 22
    package = root / 'recipe.ozmp'
    studio.apply(source, [dict(step=0, set=dict(orbit=.32, curve=.65, dollyZoom=True))], package)
    copy = root / 'recipe.ozm'
    studio.run('unpack', package, '--out', copy)
    shot = studio.inspect(copy)
    assert all(s['tracking'] == [.65, True, True] for s in shot['routes']['main'])
    assert shot['scenes'][0]['planes'][0][14] == .26
    try:
        studio.apply(source, [dict(step=1, set=dict(orbit=12))], root / 'invalid.ozmp')
        raise AssertionError('Out of range recipe accepted')
    except subprocess.CalledProcessError:
        assert not (root / 'invalid.ozmp').exists()
    layers = root / 'layers.ozmp'
    studio.run('depth', source, '--layers', '9', '--out', layers)
    studio.run('unpack', layers, '--out', root / 'layers.ozm')
    state = studio.inspect(root / 'layers.ozm')
    assert max(len(scene['overlays']) for scene in state['scenes']) == 8
    bridge = root / 'bridge.ozmp'
    studio.run('expand', 'examples/Window.ozm', '--bridge', '--out', bridge)
    studio.run('unpack', bridge, '--out', root / 'bridge.ozm')
    state = studio.inspect(root / 'bridge.ozm')
    assert all(len(s['quad']) == 4 for s in state['routes'][state['active']][:2])
    for preset in ['prores-422','alpha-4444'] + (['8k-prores'] if '--8k' in sys.argv else []):
        output = root / (preset + '.mov')
        studio.render(source, output, preset)
        stream = json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams',
                                                      '-of','json',output]))['streams'][0]
        assert stream['codec_name'] == 'prores' and stream['nb_frames']=='24'
        if preset.startswith('8k'):
            assert (stream['width'], stream['height']) == (7680,4320)
        if preset.startswith('alpha'):
            alpha = subprocess.check_output(['ffmpeg','-v','error','-ss','0.5',
                    '-i',output,'-frames:v','1','-vf','alphaextract,format=gray','-f','rawvideo','-'])
            assert min(alpha)==0 and max(alpha)>240
        print('PASS', preset, stream['pix_fmt'], flush=True)
    assert manifest.read_bytes()==before
    print('PASS mesh, motion SDK, perspective bridge, nine depth planes and source integrity')
