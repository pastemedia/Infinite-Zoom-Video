"""Check layer ordering, transitions, portable media, timeline and recent projects."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from video import fixture

exe = Path(sys.argv[1]).resolve()


def run(*args, code=0):
    result = subprocess.run([exe, *args], capture_output=True, timeout=120)
    assert result.returncode == code, (args, result.returncode, result.stderr[-500:])
    return result.stdout


with tempfile.TemporaryDirectory() as temp:
    root = Path(temp)
    folder = root / 'layers.ozm'
    manifest = folder / 'project.json'
    clips = []
    for color in ['red', 'blue']:
        source = root / (color + '.mp4')
        subprocess.run(['ffmpeg', '-v', 'error', '-f', 'lavfi', '-i',
                        f'color=c={color}:s=192x108:r=24:d=2', '-c:v', 'libx264', source], check=True)
        if not clips:
            project = fixture(folder, source)
            base = project.pop('video')
            project.update(schemaVersion=8, shutter=0)
        shutil.copyfile(source, folder / source.name)
        clips.append(dict(base, uri=source.name, sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                          first=0, last=24, effect='Cut', transitionFrames=0))


    def save(items):
        project['clips'] = items
        manifest.write_text(json.dumps(project))


    def sequence(label):
        dest = root / label
        run('render', '--project', folder, '--preset', 'png-sequence', '--out', dest)
        return [p.read_bytes() for p in sorted(dest.glob('*.png'))]


    save(clips)
    run('validate', '--project', folder)
    run(folder, '--layers-test', '-platform', 'offscreen')
    run(folder, '--gallery-test', root / 'recent.png', '-platform', 'offscreen')
    assert (root / 'recent.png').stat().st_size > 1024
    blue = sequence('blue')
    save(clips[::-1])
    red = sequence('red')
    assert len(blue) == len(red) == 24 and red[10] != blue[10]
    edges = set()
    for effect in ['Fade', 'Slide', 'Zoom', 'Wipe']:
        save([clips[0], dict(clips[1], effect=effect, transitionFrames=5)])
        frames = sequence(effect)
        assert frames[10] == blue[10] and frames[1] != blue[1] and frames[-2] != blue[-2]
        edges.add(frames[1])
    assert len(edges) == 4
    save(clips * 2)
    package = root / 'four.ozmp'
    restored = root / 'reopened.ozm'
    run('package', '--project', folder, '--out', package)
    run('unpack', '--project', package, '--out', restored)
    assert len(list(restored.glob('*.mp4'))) == 2
    assert len(json.loads(run('inspect', '--project', restored))['clips']) == 4
    run('render', '--project', restored, '--preset', 'png-sequence', '--out', root / 'four')
    for invalid in [clips * 3, [dict(base, effect='Fade', transitionFrames=50)],
                    [dict(base, effect='Unknown', transitionFrames=2)]]:
        save(invalid)
        run('validate', '--project', folder, code=2)
    key = dict(percent=100, x=.8, y=.25, scale=.3, opacity=0)
    moving = dict(clips[1], motion=[key])
    save([clips[0], moving])
    run('validate', '--project', folder, code=2)
    project['schemaVersion'] = 9
    save([dict(clips[0], effect='Fade', transitionFrames=4), moving])
    run(folder, '--layers-test', '-platform', 'offscreen')
    save([clips[0], moving])
    animated = sequence('animated')
    assert animated[0] == blue[0] and animated[-1] == red[-1]
    assert animated[10] not in (blue[10], red[10])
    package = root / 'animated.ozmp'
    restored = root / 'motion.ozm'
    run('package', '--project', folder, '--out', package)
    run('unpack', '--project', package, '--out', restored)
    assert json.loads(run('inspect', '--project', restored))['clips'][1]['motion'] == [key]
    for keys in [[key, key], [dict(key, percent=0)], [dict(key, scale=0)], [dict(key, x=2)], []]:
        save([dict(moving, motion=keys)])
        run('validate', '--project', folder, code=2)
    def with_curve(name):
        return dict(moving, motion=[dict(key, curve=name)])

    save([with_curve('Hold')])
    run('validate', '--project', folder, code=2)
    project['schemaVersion'] = 10
    save([with_curve('Unknown')])
    run('validate', '--project', folder, code=2)
    samples = {animated[6]}
    for name in ['Linear', 'Ease in', 'Ease out', 'Hold']:
        save([clips[0], with_curve(name)])
        frames = sequence(name.replace(' ', ''))
        assert frames[0] == blue[0] and frames[-1] == red[-1]
        if name == 'Hold':
            assert frames[6] == blue[6]
        samples.add(frames[6])
    assert len(samples) == 5
    run(folder, '--layers-test', '-platform', 'offscreen')
    run('package', '--project', folder, '--out', root / 'curve.ozmp')
    run('unpack', '--project', root / 'curve.ozmp', '--out', root / 'curve.ozm')
    reopened = json.loads(run('inspect', '--project', root / 'curve.ozm'))
    assert reopened['schemaVersion'] == 10 and reopened['clips'][1]['motion'][0]['curve'] == 'Hold'
    def styled(**appearance):
        return dict(clips[1], appearance=appearance)

    save([styled(rotation=15)])
    run('validate', '--project', folder, code=2)
    project['schemaVersion'] = 11
    for bad in [dict(rotation=181), dict(left=.6, right=.4), dict(top=-.1), dict(mask='Bad'),
                dict(blend='Bad'), dict(saturation=4), dict(gamma=0), dict(warmth='0')]:
        save([styled(**bad)])
        run('validate', '--project', folder, code=2)
    variants = [dict(mask=m) for m in ('Diamond', 'Ellipse', 'Rounded')]
    variants += [dict(rotation=40), dict(left=.4), dict(saturation=0), dict(blend='Screen'),
                 dict(blend='Multiply')]
    unique = {blue[10]}
    for i, style in enumerate(variants):
        save([clips[0], styled(**style)])
        unique.add(sequence('style' + str(i))[10])
    assert len(unique) == len(variants) + 1
    style = dict(rotation=-22, mask='Rounded', blend='Overlay', top=.12, left=.05, right=.07,
                 bottom=.02, exposure=.3, warmth=-.1, saturation=1.25, gamma=.9, contrast=1.1)
    save([clips[0], dict(with_curve('Linear'), appearance=style)])
    run(folder, '--layers-test', '-platform', 'offscreen')
    run('package', '--project', folder, '--out', root / 'looks.ozmp')
    run('unpack', '--project', root / 'looks.ozmp', '--out', root / 'looks.ozm')
    reopened = json.loads(run('inspect', '--project', root / 'looks.ozm'))
    assert reopened['schemaVersion'] == 11 and reopened['clips'][1]['appearance'] == style
    poly = dict(mask='Polygon', polygon=[[.1, .2], [.9, .1], [.65, .9], [.15, .7]])
    turn = dict(clips[1], motion=[dict(key, scale=.5, x=.5, y=.5, opacity=1, spin=90)])
    for clip in [turn, styled(**poly), styled(feather=.1), styled(keyColor='#0000ff')]:
        save([clip])
        run('validate', '--project', folder, code=2)
    project['schemaVersion'] = 12
    for invalid in [dict(mask='Polygon'), dict(mask='Polygon', polygon=[[0,0],[1,1],[1,0],[0,1]]),
                    dict(polygon=[[0,0],[1,0],[0,1]]), dict(feather=.6), dict(keyColor='blue'),
                    dict(softness=-.1), dict(tolerance=1.1)]:
        save([styled(**invalid)])
        run('validate', '--project', folder, code=2)
    save([dict(clips[0], motion=[dict(key, spin=1500)])])
    run('validate', '--project', folder, code=2)
    save([clips[0], styled(keyColor='#0000ff', tolerance=.1, saturation=0)])
    assert sequence('keyed') == red
    save([clips[0], styled(**poly)])
    hard = sequence('polygon')
    save([clips[0], styled(**poly, feather=.12)])
    soft = sequence('feather')
    assert len({blue[10], red[10], hard[10], soft[10]}) == 4
    save([clips[0], turn])
    rotated = sequence('rotation')
    assert rotated[0] == blue[0] and rotated[10] != blue[10] and rotated[-1] != blue[-1]
    save([clips[0], dict(turn, appearance=dict(**poly, feather=.1, keyColor='#00ff00'))])
    run(folder, '--layers-test', '-platform', 'offscreen')
    run('package', '--project', folder, '--out', root / 'effects.ozmp')
    run('unpack', '--project', root / 'effects.ozmp', '--out', root / 'effects.ozm')
    restored = json.loads(run('inspect', '--project', root / 'effects.ozm'))
    assert restored['schemaVersion'] == 12
    assert restored['clips'][1]['motion'][0]['spin'] == 90
    assert restored['clips'][1]['appearance']['polygon'] == poly['polygon']
    mask_key = dict(percent=80, points=[[.3,.2],[.8,.25],[.9,.8],[.5,.65]])
    anim = dict(**poly, maskKeys=[mask_key])
    save([styled(**anim)])
    run('validate', '--project', folder, code=2)
    project['schemaVersion'] = 13
    for invalid in [dict(**poly, maskKeys=[mask_key, mask_key]),
                    dict(**poly, maskKeys=[dict(mask_key, percent=0)]),
                    dict(**poly, maskKeys=[dict(mask_key, points=mask_key['points'][:3])]),
                    dict(**poly, maskKeys=[dict(mask_key, points=[[0,0],[1,1],[1,0],[0,1]])]),
                    dict(spill=.4), dict(keyColor='#0000ff', spill=1.1)]:
        save([styled(**invalid)])
        run('validate', '--project', folder, code=2)
    save([clips[0], styled(**anim)])
    masks = sequence('animated-mask')
    assert masks[0] == hard[0] and masks[10] != hard[10]
    save([clips[0], styled(mask='Polygon', polygon=mask_key['points'])])
    assert masks[-1] == sequence('held-mask')[-1]
    color = dict(keyColor='#0000b0', tolerance=.1, softness=.1)
    save([clips[0], styled(**color)])
    fringe = sequence('fringe')
    save([clips[0], styled(**color, spill=.9)])
    assert sequence('suppressed')[10] != fringe[10]
    save([clips[0], dict(turn, appearance=dict(**anim, **color, spill=.9))])
    run('package', '--project', folder, '--out', root / 'matte.ozmp')
    run('unpack', '--project', root / 'matte.ozmp', '--out', root / 'matte.ozm')
    restored = json.loads(run('inspect', '--project', root / 'matte.ozm'))
    assert restored['schemaVersion'] == 13
    info = restored['clips'][1]['appearance']
    assert info['maskKeys'] == [mask_key] and info['spill'] == .9
    save([styled(**poly, inverted=True)])
    run('validate', '--project', folder, code=2)
    project['schemaVersion'] = 14
    key = dict(percent=100, feather=.12)
    for invalid in [dict(**poly, inverted='yes'), dict(inverted=True), dict(featherKeys=[]),
                    dict(featherKeys=[key, key]), dict(featherKeys=[dict(key, feather=.51)]),
                    dict(featherKeys=[dict(key, percent=0)])]:
        save([styled(**invalid)])
        run('validate', '--project', folder, code=2)
    save([clips[0], styled(**poly, inverted=True)])
    assert sequence('inverse')[10] not in (hard[10], red[10], blue[10])
    save([clips[0], styled(**poly, featherKeys=[key])])
    ramp = sequence('ramp')
    assert ramp[0] == hard[0] and ramp[-1] == soft[-1] and ramp[10] not in (soft[10], hard[10])
    save([clips[0], dict(turn, appearance=dict(**anim, inverted=True, featherKeys=[key]))])
    run('package', '--project', folder, '--out', root / 'inverse.ozmp')
    run('unpack', '--project', root / 'inverse.ozmp', '--out', root / 'inverse.ozm')
    restored = json.loads(run('inspect', '--project', root / 'inverse.ozm'))
    info = restored['clips'][1]['appearance']
    assert restored['schemaVersion'] == 14 and info['inverted'] and info['featherKeys'] == [key]
    part = dict(operation='Subtract', mask='Diamond')
    save([styled(**poly, extraMasks=[part])])
    run('validate', '--project', folder, code=2)
    project['schemaVersion'] = 15
    for invalid in [[], [part]*4, [dict(part, operation='Union')], [dict(part, mask='None')],
                    [dict(part, extraMasks=[part])], [dict(part, featherKeys=[key, key])]]:
        save([styled(**poly, extraMasks=invalid)])
        run('validate', '--project', folder, code=2)
    save([styled(extraMasks=[part])])
    run('validate', '--project', folder, code=2)
    # A small square overlaps the left half of the base rectangle.
    base = dict(mask='Polygon', polygon=[[.35,.1],[.9,.1],[.9,.9],[.35,.9]])
    square = dict(mask='Polygon', polygon=[[.1,.2],[.6,.2],[.6,.8],[.1,.8]])
    def combined(label, parts):
        save([clips[0], styled(**base, extraMasks=parts)])
        return sequence(label)
    add = dict(square, operation='Add')
    subtract = dict(square, operation='Subtract')
    union = combined('union', [add])
    difference = combined('difference', [subtract])
    overlap = combined('overlap', [dict(square, operation='Intersect')])
    assert len({union[10], difference[10], overlap[10], red[10], blue[10]}) == 5
    assert combined('restore', [subtract, add]) == union
    assert combined('cut', [add, subtract]) == difference
    stack = [dict(**anim, operation='Subtract', featherKeys=[key]), add, dict(part, operation='Intersect')]
    combined_frames = combined('stack', stack)
    assert combined_frames[0] != combined_frames[10] != combined_frames[-1]
    run('package', '--project', folder, '--out', root / 'stack.ozmp')
    run('unpack', '--project', root / 'stack.ozmp', '--out', root / 'stack.ozm')
    restored = json.loads(run('inspect', '--project', root / 'stack.ozm'))
    assert restored['schemaVersion'] == 15 and restored['clips'][1]['appearance']['extraMasks'] == stack
    handles = [[.16, 0]] * 4
    curve = dict(**poly, handles=handles)
    save([styled(**curve)])
    run('validate', '--project', folder, code=2)
    save([styled(**poly, extraMasks=[dict(**curve, operation='Add')])])
    run('validate', '--project', folder, code=2)
    project['schemaVersion'] = 16
    for bad in [dict(expansion=.1), dict(mask='Ellipse', handles=handles),
                dict(**curve, expansion=-.26), dict(**poly, handles=[]),
                dict(**poly, handles=handles[:-1]),dict(**poly,handles=[[2,0]]*4),
                dict(**poly, handles=[[0,'x']]*4)]:
        save([styled(**bad)])
        run('validate', '--project', folder, code=2)
    shapes = {hard[10]}
    for i,amount in enumerate([0,.04,-.04]):
        save([clips[0], styled(**curve, expansion=amount)])
        shapes.add(sequence('curve'+str(i))[10])
    assert len(shapes)==4
    extra = dict(**square, handles=handles, expansion=-.03, operation='Subtract')
    save([clips[0],styled(**anim,handles=handles,expansion=.02,extraMasks=[extra])])
    frames = sequence('animated-curve')
    assert frames[0] != frames[10] != frames[-1]
    run('package', '--project', folder, '--out', root / 'curve-mask.ozmp')
    run('unpack', '--project', root / 'curve-mask.ozmp', '--out', root / 'curve-mask.ozm')
    restored = json.loads(run('inspect', '--project', root / 'curve-mask.ozm'))
    info = restored['clips'][1]['appearance']
    assert restored['schemaVersion'] == 16 and info['handles'] == handles and info['extraMasks']==[extra]
    controls = dict(percent=80, controls=[[.05,.1]]*4+[[.3,-.1]]*4)
    ramp = dict(vertical=False, end=.18)
    save([styled(**curve, maskOpacity=.4)])
    run('validate', '--project', folder, code=2)
    project['schemaVersion'] = 17
    for bad in [dict(maskOpacity=.4), dict(**curve, incoming=handles[:2]),
                dict(**curve, handleKeys=[controls]),dict(**poly,maskOpacity=1.1),
                dict(**poly,opacityKeys=[dict(percent=0,opacity=.4)]),
                dict(**poly,featherRamp=dict(vertical=1,end=.3)),
                dict(**anim,handleKeys=[dict(controls,controls=handles)])]:
        save([styled(**bad)])
        run('validate', '--project', folder, code=2)
    def matte(label, **settings):
        save([clips[0],styled(**settings)])
        return sequence(label)
    alpha = matte('alpha', **poly, maskOpacity=0, opacityKeys=[dict(percent=100,opacity=1)])
    assert alpha[0]==red[0] and alpha[-1]==hard[-1] and alpha[10] not in (hard[10],red[10])
    horizontal = matte('horizontal',**poly,featherRamp=ramp)
    vertical = matte('vertical',**poly,featherRamp=dict(ramp,vertical=True))
    assert len({horizontal[10],vertical[10],hard[10]})==3
    incoming = [[.3,.07]]*4
    split = matte('split',**curve,incoming=incoming)
    assert split[10] not in shapes
    shape = dict(**curve, incoming=incoming, maskKeys=[dict(percent=80,points=poly['polygon'])],handleKeys=[controls])
    moving = matte('moving',**shape)
    assert moving[0]==split[0] and moving[10]!=split[10] and moving[-1]!=moving[10]
    part = dict(**shape,operation='Subtract',featherRamp=ramp,maskOpacity=.6)
    save([styled(**poly,extraMasks=[part])])
    run('package','--project',folder,'--out',root/'controls.ozmp')
    run('unpack','--project',root/'controls.ozmp','--out',root/'controls.ozm')
    restored=json.loads(run('inspect','--project',root/'controls.ozm'))
    assert restored['schemaVersion']==17 and restored['clips'][0]['appearance']['extraMasks']==[part]
    print('PASS: independent handles, control animation, opacity, spatial feather and package')
    print('PASS: cubic handles, expansion, animated masks, schema 16 and package')
    print('PASS: ordered mask operations, independent animation, schema 15 and package')
    print('PASS: inversion, animated feather, schema validation and package')
    print('PASS: animated mask, endpoint hold, spill suppression and package')
    print('PASS: polygon, feather, source color key, animated rotation and package')
    print('PASS: rotation, crop, masks, blending, color, rotated handles and package')
    print('PASS: easing, posters, key dragging, canvas move and resize, undo')
    print('PASS: video keyframes, timeline zoom and transition handles')
    print('PASS: order, four transitions, four layers, deduplication, file drop, trim, move, undo and gallery')
