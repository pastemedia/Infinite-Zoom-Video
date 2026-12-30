"""Generate the two original vector views used for alignment checks."""
import hashlib
import json
from pathlib import Path
import random

rng = random.Random(406)
folder = Path(__file__).parent / "Canal.ozm"
folder.mkdir(exist_ok=True)
art = []


def rect(x, y, w, h, fill, radius=0):
    art.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{radius}" fill="#{fill}"/>')


def disk(x, y, r, fill):
    art.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="#{fill}"/>')


def path(d, color, width):
    art.append(f'<path d="{d}" stroke="#{color}" stroke-width="{width}" fill="none"/>')


rect(0, 0, 1600, 900, 'ecd8ad')
for row in range(9):
    for col in range(12):
        x, y = 134 * col + 6, 100 * row + 5
        garden = rng.random() < .19
        rect(x, y, 122, 90, '93bc82' if garden else 'dab989', 9)
        for a in range(3):
            for b in range(2):
                u, v = x + 4 + 39*a, y + 5 + 42*b
                if garden or rng.random() < .18:
                    disk(u+18, v+15, rng.randint(10, 18), rng.choice(['267769', '438566','6f9c59']))
                    disk(u+14, v+11, 8, '9abb67')
                else:
                    w, h = rng.randrange(24, 36), rng.randrange(21, 35)
                    rect(u+3, v+4, w, h, 'ab805d', 2)
                    rect(u, v, w, h, rng.choice(['e97450','a34537','f0a24a','ffedc9','578491','bd5545']), 2)
                    rect(u+2, v+2, w//2, h-4, 'ffce8a', 1)
                    if rng.random() < .45:
                        rect(u+w-8, v+5, 5, 7, '633d3d')
canal = 'M -100 660 C 320 800 340 465 670 430 S 1010 120 1330 245 S 1540 220 1700 170'
for color, width in [('955f45', 166), ('fff0c4', 152), ('328683', 130), ('32b8b0', 116), ('4dcabd', 85)]:
    path(canal, color, width)
for x, y, angle in [(242, 639, -25), (536, 459, -19), (865, 329, -49), (1270, 225, 15)]:
    art.append(f'<g transform="translate({x} {y}) rotate({angle})">')
    rect(-21, -98, 42, 196, '533935', 6)
    rect(-17, -98, 34, 196, 'fff0c4', 4)
    rect(-12, -88, 24, 176, 'e99556', 2)
    for yy in range(-80, 81, 16):
        rect(-12, yy, 24, 3, 'c97147')
    art.append('</g>')
for x, y, angle in [(160,681,-10), (393,537,-40), (649,425,-10), (697,442,-16),
                    (778,410,-30), (950,263,-35), (1154,219,4), (1418,269,6)]:
    art.append(f'<g transform="translate({x} {y}) rotate({angle})">')
    rect(-47,-6,28,2,'b1f7dc')
    rect(-35,7,16,2,'b1f7dc')
    rect(-15,-6,36,16,'136575',8)
    rect(-17,-9,36,16,'fff9db',8)
    rect(-10,-7,18,12,'dc5733',3)
    rect(6,-5,3,8,'782f28',1)
    art.append('</g>')

scenes = []
for name, box in [('Canal','0 0 1600 900'),('Bridges','480 180 640 360')]:
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" width="1600" height="900" viewBox="{box}">\n'
    data = (svg + '\n'.join(art) + '\n</svg>\n').encode()
    (folder / (name+'.svg')).write_bytes(data)
    scenes.append(dict(id=name, uri=name+'.svg', sha256=hashlib.sha256(data).hexdigest()))
steps = [dict(scene=s['id'],x=.21,y=.32,scale=.32,transition='Hard') for s in scenes]
project = dict(schemaVersion=2, id="Canal", width=1920,height=1080, fps=30,seconds=5,
               mode="Forward",active="main",routes=dict(main=[dict(**s,keys=[]) for s in steps]),
               audio={},captions=[],scenes=scenes)
(folder/'project.json').write_text(json.dumps(project,indent=2)+'\n')
