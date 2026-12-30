"""Check portable two-track projects and measure the decoded left and right channels."""
from pathlib import Path
import hashlib
import json
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import wave



def invoke(*args, code=0):
    result = subprocess.run([exe, *args], capture_output=True, timeout=180)
    assert result.returncode == code, (result.returncode, result.stderr[-500:])


def fixture(folder):
    # Independent, seeded noise in opposite channels. Leave a gap before the second onset.
    rng = random.Random(48)
    tracks = []
    for i in range(2):
        path = folder / f'channel{i}.wav'
        with wave.open(str(path), 'wb') as stream:
            stream.setparams((2, 2, 48000, 0, 'NONE', 'uncompressed'))
            stream.writeframes(b''.join(struct.pack('<hxx' if i == 0 else '<xxh', rng.randint(-6000, 6000))
                                       for _ in range(48000)))
        tracks.append(dict(uri=path.name, sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
                           gain=-3, delay=.5*i, fade=.02, trim=0))
    tracks[0]['second'] = tracks[1]
    file = folder / 'project.json'
    doc = json.loads(file.read_text())
    doc.update(schemaVersion=6, audio=tracks[0], seconds=2, fps=24)
    file.write_text(json.dumps(doc))


def verify(movie):
    raw = subprocess.check_output(['ffmpeg', '-v', 'error', '-i', movie, '-map', '0:a',
                                   '-ar', '48000', '-ac', '2', '-f', 's16le', '-'])
    def level(t, channel):
        block = raw[round(t*48000)*4:round((t+.1)*48000)*4]
        return sum(abs(v[channel]) for v in struct.iter_unpack('<hh', block)) / 4800
    for t, expected in [(.2, (True, False)), (.7, (True, True)), (1.2, (False, True)), (1.7, (False, False))]:
        for channel, active in enumerate(expected):
            value = level(t, channel)
            assert (value > 500 if active else value < 150), (t, channel, value)


if __name__ == '__main__':
    exe = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        folder = root / 'mix.ozm'
        shutil.copytree('examples/Window.ozm', folder)
        fixture(folder)
        archive = root / 'mix.ozmp'
        copy = root / 'copy.ozm'
        movie = root / 'stereo.mp4'
        invoke('package', '--project', folder, '--out', archive)
        invoke('unpack', '--project', archive, '--out', copy)
        assert len(list(copy.glob('*.wav'))) == 2
        invoke('render', '--project', copy, '--preset', '720p-mp4', '--out', movie)
        verify(movie)
        second = json.loads((copy / 'project.json').read_text())['audio']['second']
        (copy / second['uri']).unlink()
        invoke('validate', '--project', copy, code=3)
        print('PASS: two WAVs, stereo channel separation, timing, overlap, silence and missing second asset')
