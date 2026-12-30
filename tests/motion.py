"""Check template portability, schema validation and caption animation frames."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()


def run(*args, code=0):
    result = subprocess.run([exe, *args], capture_output=True, timeout=120)
    assert result.returncode == code, (args, result.stderr[-600:])


with tempfile.TemporaryDirectory() as td:
    root = Path(td)
    archive = root / 'animated.ozmp'
    template = Path('examples/Harbor.ozt')
    run('apply-template', '--project', 'examples/Five.ozm',
        '--template', template, '--out', archive, code=2)
    run('apply-template', '--project', 'examples/Window.ozm',
        '--template', template, '--out', archive)
    project = root / 'animation.ozm'
    run('unpack', '--project', archive, '--out', project)
    run('validate', '--project', project)
    exported = root / 'export.ozt'
    run('template', '--project', project, '--out', exported)
    run('template', '--project', project, '--out', exported, code=2)
    data = json.loads(exported.read_text())
    assert data['captions'] == json.loads(template.read_text())['captions']
    assert 'scene' not in data['moves'][0] and 'seamStops' not in data['moves'][0]
    file = project / 'project.json'
    p = json.loads(file.read_text())
    assert p['schemaVersion'] == 4
    p.update(seconds=1, fps=24, width=400, height=224)
    # Hold all artwork still to isolate the caption differences.
    p['routes'] = {'main': [p['routes']['main'][-1]]}
    p['active'] = 'main'
    title = p['captions'][0]
    title.update(first=2, last=22, height=.11)
    p['captions'] = [title]
    title['effect'] = 'invalid'
    file.write_text(json.dumps(p))
    run('validate', '--project', project, code=2)
    starts = set()
    for effect in ['Static', 'Fade', 'Rise', 'Pop', 'Reveal']:
        title['effect'] = effect
        file.write_text(json.dumps(p))
        directory = root / effect
        run('render', '--project', project, '--preset', 'png-sequence', '--out', directory)
        frames = [f.read_bytes() for f in sorted(directory.glob('*.png'))]
        assert len(frames) == 24 and frames[0] == frames[1] == frames[22] == frames[23]
        assert frames[12] != frames[0]
        starts.add(frames[6])
        if effect == 'Static':
            assert frames[2] == frames[12] == frames[21]
        else:
            assert frames[6] != frames[12] != frames[21]
    assert len(starts) == 5
    print('PASS: portable template, schema 4, invalid effect and five caption modes over 120 frames')
