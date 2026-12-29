"""Exercise the real CLI, worker termination and malicious archive handling."""
import os, zipfile, json, subprocess as sp, sys, time, tempfile, shutil
from pathlib import Path

exe=Path(sys.argv[1]).resolve()
def call(*args,code=0):
    r=sp.run([exe,*args],capture_output=True,text=True,timeout=120)
    assert r.returncode==code,(args,r.returncode,r.stdout[-300:],r.stderr)
    return r

with tempfile.TemporaryDirectory() as td:
    d=Path(td)
    folder=d/'demo.ozm'
    shutil.copytree('examples/Five.ozm',folder)
    src=folder/'project.json'
    data=json.loads(src.read_text())
    data.update(seconds=6,width=384,height=216)
    for i,kind in enumerate(['png','jpg','webp']):
        file=folder/('image.'+kind)
        sp.run(['ffmpeg','-loglevel','error','-f','lavfi','-i',f'testsrc2=size=480x270:rate=1','-frames:v','1',file],check=True)
        data['scenes'][i].update(uri=file.name,sha256='')
    src.write_text(json.dumps(data))
    args=['--project',folder]
    call('validate',*args)
    package=d/'portable.ozmp'
    call('package',*args,'--out',package)
    call('unpack','--project',package,'--out',os.path.relpath(d/'opened'))
    call('validate','--project',d/'opened')
    for i,name in enumerate(['../escape','/absolute','C:/drive','assets/file.svg','project.json']):
        unsafe=d/f'bad{i}.ozmp'
        with zipfile.ZipFile(unsafe,'w') as z:
            z.writestr(name,'invalid')
        call('unpack','--project',unsafe,'--out',d/'rejected',code=6)
        assert not (d/'escape').exists() and not (d/'rejected').exists()
    call('render',*args,'--preset','unknown',code=4)
    out=d/'frames'
    render=['render',*args,'--out',out,'--preset','png-sequence']
    p=sp.Popen([exe,*render],stdout=sp.PIPE,text=True)
    for line in p.stdout:
        if json.loads(line).get('frame',0)>60:
            p.kill()
            break
    p.wait()
    job=d/'frames.job'
    assert not out.exists() and len(json.loads((job/'manifest.json').read_text())['frames'])>=60
    first=job/'000000.png'
    before=first.read_bytes()
    first.write_bytes(b'corrupt')
    data['seconds']=7
    src.write_text(json.dumps(data))
    call(*render,'--resume',code=6)
    data['seconds']=6
    src.write_text(json.dumps(data))
    call(*render,'--resume')
    assert (out/first.name).read_bytes()==before and len(list(out.glob('*.png')))==180
    call(*render,code=6)
    (folder/'image.png').unlink()
    call('validate',*args,code=3)
    print('PASS: mixed formats, interrupted worker, stale snapshot, checkpoint repair, 180 frames, missing asset')
