"""Compare warm CPU image-worker latency and exact output across two editor builds."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import statistics
import subprocess
import time


def project(exe, fixture):
    scene = {'Perspective': 'Window', 'Orbit': 'Orbit'}.get(fixture, 'Endless')
    path = f'examples/{scene}.ozm'
    data = json.loads(subprocess.check_output([exe, 'inspect', '--project', path]))
    for move in data['routes'][data['active']]:
        if fixture == 'Feather':
            move.update(transition='Feather', feather=48, mask=[
                [.5+.47*math.cos(i*math.pi/12), .5+.47*math.sin(i*math.pi/12)] for i in range(24)])
        if fixture == 'Focus':
            data['schemaVersion'] = 21
            move['rig'] = [0]*7 + [1,-1,-1,0,0,0]
            move['flight'] = dict(eye=[], aim=[], effects=[0]*10+[1])
    return data


def measure(exe, data, width):
    samples = []
    checksum = hashlib.sha256()
    height = width*9//16
    with subprocess.Popen([exe, 'image-worker'], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        for n in range(-1, 12):
            request = dict(project=data, width=width, height=height, draft=True,
                           frame=int(data['fps']*data['seconds']*(max(0,n)+.5)/12))
            packet = json.dumps(request).encode()+b'\n'
            start = time.perf_counter()
            proc.stdin.write(packet)
            proc.stdin.flush()
            header = json.loads(proc.stdout.readline())
            if header.get('bytes') != width*height*4:
                raise RuntimeError(header)
            frame = proc.stdout.read(header['bytes'])
            elapsed = (time.perf_counter()-start)*1000
            if len(frame) != header['bytes']:
                raise RuntimeError('Truncated worker frame')
            if n >= 0:
                samples.append(elapsed)
                checksum.update(frame)
    return statistics.mean(samples), checksum.hexdigest()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('builds', type=Path, nargs='+')
    parser.add_argument('--width', type=int, default=960)
    parser.add_argument('--runs', type=int, default=3)
    fixtures = ('Endless', 'Orbit', 'Perspective', 'Feather', 'Focus')
    parser.add_argument('--fixtures', choices=fixtures, nargs='+', default=fixtures)
    args = parser.parse_args()
    if args.runs < 1 or not 16 <= args.width <= 3840:
        parser.error('Use a positive run count and a width from 16 to 3840')
    for fixture in args.fixtures:
        data = project(args.builds[0], fixture)
        timings = {exe: [] for exe in args.builds}
        hashes = set()
        for i in range(args.runs):
            for exe in args.builds[::1 if i%2==0 else -1]:
                elapsed, digest = measure(exe, data, args.width)
                timings[exe].append(elapsed)
                hashes.add(digest)
        results = {str(exe): round(statistics.median(v), 2) for exe, v in timings.items()}
        print(fixture, results, *hashes, flush=True)
        if len(hashes) != 1:
            raise SystemExit('Frame mismatch')
