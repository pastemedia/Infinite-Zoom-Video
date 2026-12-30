"""Optional release test with the deployed model, runtime and encoders."""
import json
import pathlib
import shutil
import subprocess
import sys
import tempfile

exe = pathlib.Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as td:
    root = pathlib.Path(td)
    src = root/'test.ozm'
    shutil.copytree('examples/Five.ozm', src)
    path = src/'project.json'
    data = json.loads(path.read_text())
    data.update(seconds=1, fps=24)
    path.write_text(json.dumps(data))

    def run(command, filename, *args):
        output = root/filename
        result = subprocess.check_output([exe, command, '--project', src, '--out', output, *args],
                                         text=True, timeout=240)
        assert output.stat().st_size > 1000
        print(result.splitlines()[-1], flush=True)
        return result

    assert 'Photo depth' in run('depth', 'photo.ozmp')
    run('expand', 'outer.ozmp', '--neural')
    result = run('render', 'movie.mp4', '--preset', '2160p-mp4')
    assert 'encoder-fallback' in result or any(name in result for name in ("h264_nvenc", "h264_qsv", "h264_amf"))
    probe = shutil.which('ffprobe', path=str(exe.parent)) or 'ffprobe'
    video = json.loads(subprocess.check_output([probe, '-v', 'error', '-show_streams',
                                               '-of', 'json', root/'movie.mp4']))['streams'][0]
    assert (video['width'], video['height'], video['codec_name'], video['nb_frames']) == (3840, 2160, 'h264', '24')
