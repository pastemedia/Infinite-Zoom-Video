"""Run the release-size exports in a new directory and independently probe them."""
from pathlib import Path
import json, shutil, subprocess as sp, sys, tempfile, time
exe=Path(sys.argv[1]).resolve()
out=Path(sys.argv[2]).resolve()
out.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory() as d:
    small=Path(d)/'low.ozm'
    shutil.copytree('examples/Five.ozm',small)
    spec=small/'project.json'
    project=json.loads(spec.read_text())
    project.update(seconds=15)
    spec.write_text(json.dumps(project))
    for name,folder,preset,w,h,count in [
        ('low',small,'720p-webm',1280,720,450),
        ('InfiniteBook','examples/InfiniteBook.ozm','1080p-webm',1920,1080,300),
        ('Journey','examples/Journey.ozm','1080p-webm',1920,1080,900)]:
        dest=out/(name+'.webm')
        start=time.monotonic()
        sp.run([exe,'render','--project',folder,'--out',dest,'--preset',preset,'--resume'],check=True,stdout=sp.DEVNULL)
        elapsed=time.monotonic()-start
        probe=json.loads(sp.check_output(['ffprobe','-v','error','-count_frames','-show_streams','-show_format','-of','json',dest]))
        video=probe['streams'][0]
        assert (video['width'],video['height'],video['r_frame_rate'],int(video['nb_read_frames']))==(w,h,'30/1',count)
        assert abs(float(probe['format']['duration'])-count/30)<.001
        print(name, count, round(elapsed,2), dest.stat().st_size,flush=True)
