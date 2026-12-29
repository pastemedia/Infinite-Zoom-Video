"""Generate original miniature landscapes and a recursive book. No downloaded assets."""
import random, math, hashlib, json
from pathlib import Path

def art(i,book):
    rng=random.Random(42+i)
    night,mid,sky,sun=[
        ('11253a','277980','98c8b3','ffd184'),('201c3e','794660','e28a68','ffe4aa'),
        ('102943','2a596d','46a9af','f9d989'),('172238','535780','be94a9','ffe2bb'),
        ('0e3034','266053','98b678','ffe499')][i%5]
    s=f"""<svg xmlns="http://www.w3.org/2000/svg" width="1600" height="900" viewBox="0 0 1600 900">
    <defs><linearGradient id="a" x2="0" y2="1"><stop stop-color="#{mid}"/><stop offset="1" stop-color="#{sky}"/></linearGradient></defs>
    <rect width="1600" height="900" fill="url(#a)"/>"""
    def path(d,c):return f'<path d="{d}" fill="#{c}"/>'
    for j in range(100):
        s+=f'<circle cx="{rng.randrange(1600)}" cy="{rng.randrange(500)}" r="{rng.choice([1,1,2,3])}" fill="#{sun}"/>'
    x=300 if i%2==0 else 1300
    s+=f'<circle cx="{x}" cy="260" r="114" fill="#{sun}"/>'
    for r in [129,141,180]:
        s+=f'<circle cx="{x}" cy="260" r="{r}" stroke="#{sun}" fill="none"/>'
    for j in range(7):
        x1=x+rng.randint(-230,230)
        y=rng.randrange(180,380)
        s+=path(f'M{x1} {y} q20 0 24 9 q6 -11 24 -11 q-15 3 -24 18 Z',night)
    for j,c in enumerate([sky,mid,night]):
        base=470+j*95
        points=' '.join(f'{x} {base+rng.randrange(-120,70)}' for x in range(0,1650,80))
        s+=path('M0 900 L'+points+' L1600 900 Z',c)
    s+=path('M0 660 H1600 V900 H0 Z',mid)
    for j in range(130):
        xx=rng.randrange(1600);y=rng.randrange(670,900)
        s+=path(f'M{xx} {y} h{rng.randrange(20,140)} l-24 2 Z',sky if j%5 else sun)
    for x1 in [0,1600]:
        for j in range(25):
            x=abs(x1-rng.randrange(340));y=rng.randrange(735,980)
            w=rng.randrange(26,110)
            s+=path(f'M{x-w} {y} l{w} {-w*4} l{w} {w*4} Z',night)
    if book:
        s+=path('M380 185 Q600 120 800 205 Q1000 120 1220 185 V738 Q1000 673 800 758 Q600 673 380 738 Z',night)
        s+=path('M400 200 Q600 150 800 225 Q1000 150 1200 200 V708 Q1000 658 800 733 Q600 658 400 708 Z',sun)
    else:
        s+=path('M425 675 V245 L800 95 1175 245 V675 Z',night)
        for y in [120,132,153]:
            s+=f'<path d="M450 {y+135} L800 {y} L1150 {y+135}" stroke="#{sun}" fill="none" stroke-width="3"/>'
    for j,c in enumerate([night,sun,night,sun,night]):
        d=[44,33,30,11,8][j]
        s+=f'<rect x="{480-d}" y="{270-d}" width="{640+d*2}" height="{360+d*2}" fill="#{c}"/>'
    s+=f'<circle cx="800" cy="450" r="80" fill="#{sun}"/></svg>'
    return s

for name,n,mode,duration in [('Journey',10,'Forward',30),('InfiniteBook',3,'Loop',10),('Five',5,'Forward',10)]:
    folder=Path(__file__).parent/(name+'.ozm')
    folder.mkdir(exist_ok=True)
    scenes=[];steps=[]
    for i in range(n):
        f=folder/f'{i+1:02}.svg'
        f.write_bytes(art(i,mode=='Loop').encode())
        scenes.append(dict(id=str(i),uri=f.name,sha256=hashlib.sha256(f.read_bytes()).hexdigest()))
        steps.append(dict(scene=str(i),x=.3,y=.3,scale=.4,transition='Hard'))
    data=dict(schemaVersion=1,id=name,width=1920,height=1080,fps=30,seconds=duration,mode=mode,active='main',routes=dict(main=steps),scenes=scenes)
    (folder/'project.json').write_text(json.dumps(data,indent=2)+'\n')
