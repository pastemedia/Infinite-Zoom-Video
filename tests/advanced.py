"""Regression tests for the isolated decoder, timed media and export controls."""
import sys, tempfile, json, wave, subprocess as sp, shutil, hashlib
from pathlib import Path

exe=Path(sys.argv[1]).resolve()
def run(*args, code=0):
    p=sp.run([exe,*args], capture_output=True, timeout=120)
    assert p.returncode==code,(args,p.stderr[-500:],p.stdout[-300:])
    return p.stdout

with tempfile.TemporaryDirectory() as td:
    root=Path(td)
    folder=root/"project.ozm"
    shutil.copytree("examples/Five.ozm", folder)
    manifest=folder/"project.json"
    src=json.loads(manifest.read_text())
    src.update(seconds=2, width=384,height=216, fps=24, schemaVersion=2)
    for s in src["routes"]["main"]:
        s["keys"]=[]
    step=src["routes"]["main"][0]
    step.update(keys=[[.15,.1,0,.5,10],[.75,-.08,.02,.2,-5]],
                mask=[[0,.5],[.5,0],[1,.5],[.5,1]],transition="Feather",feather=4)
    src["captions"]=[dict(first=3,last=20,text="Test • नमस्ते",height=.06,y=.8)]
    audio=folder/"voice.wav"
    with wave.open(str(audio),"wb") as w:
        w.setparams((1,2,48000,0,"NONE","not compressed"))
        w.writeframes(bytes(2*48000))
    src["audio"]=dict(uri=audio.name,sha256=hashlib.sha256(audio.read_bytes()).hexdigest(),delay=.2,fade=.05,gain=-2)
    manifest.write_text(json.dumps(src))
    assert json.loads(run("validate","--project",folder))["frames"]==48
    pack=root/"copy.ozmp"
    run("package","--project",folder,"--out",pack)
    copy=root/"reopened.ozm"
    run("unpack","--project",pack,"--out",copy)
    assert json.loads(run("inspect","--project",copy))["captions"]==src["captions"]
    exported=root/"test.webm"
    run("render","--project",copy,"--preset","720p-webm","--out",exported)
    streams=json.loads(sp.check_output(["ffprobe","-v","error","-show_streams","-count_frames","-of","json",exported]))["streams"]
    assert streams[0]["nb_read_frames"]=="48" and streams[1]["codec_name"]=="opus"
    pcm=sp.check_output(["ffmpeg","-v","error","-i",exported,"-map","0:a","-ac","1","-ar","48000","-f","s16le","-"])
    assert abs(len(pcm)//2-96000)<=1, len(pcm)
    mp4=root/"review Ω.mp4"
    run("render","--project",copy,"--preset","720p-mp4","--out",mp4)
    data=mp4.read_bytes()
    assert data[4:8]==b"ftyp" and data.index(b"moov") < data.index(b"mdat")
    streams=json.loads(sp.check_output(["ffprobe","-v","error","-show_streams","-count_frames","-of","json",mp4]))["streams"]
    video,sound=streams
    assert (video["codec_name"],video["pix_fmt"],video["width"],video["height"])==("h264","yuv420p",1280,720)
    assert video["nb_read_frames"]=="48" and video["r_frame_rate"]=="24/1"
    assert sound["codec_name"]=="aac" and sound["sample_rate"]=="48000"
    assert abs(float(sound["duration"])-2)<1/24
    run("render","--project",copy,"--preset","720p-mp4","--out",mp4,code=6)
    assert mp4.read_bytes()==data
    silent=root/"silent.mp4"
    slim=src.copy()
    slim.update(width=216,height=384,seconds=1,audio={})
    manifest.write_text(json.dumps(slim))
    run("render","--project",folder,"--preset","1080p-mp4","--out",silent)
    streams=json.loads(sp.check_output(["ffprobe","-v","error","-show_streams","-count_frames","-of","json",silent]))["streams"]
    assert len(streams)==1 and streams[0]["nb_read_frames"]=="24"
    assert (streams[0]["width"],streams[0]["height"])==(1080,1920)
    seq=root/"seq"
    control=root/"control"
    control.write_text("pause")
    args=["render","--project",copy,"--preset","png-sequence","--out",seq,"--control",control]
    p=sp.Popen([exe,*args],stdout=sp.PIPE,text=True)
    assert json.loads(p.stdout.readline())["stage"]=="paused"
    control.write_text("cancel")
    assert p.wait(timeout=15)==5 and not seq.exists()
    control.write_text("run")
    run(*args,"--resume")
    assert len(list(seq.glob("*.png")))==48
    data=json.loads((copy/"project.json").read_text())
    data["captions"]=[]
    (copy/"project.json").write_text(json.dumps(data))
    other=root/"other"
    run("render","--project",copy,"--preset","png-sequence","--out",other)
    for i in (0,3,19,20):
        file=f"{i:06}.png"
        assert ((seq/file).read_bytes()!=(other/file).read_bytes())==(3<=i<20)
    step["keys"].reverse()
    manifest.write_text(json.dumps(src))
    run("validate","--project",folder,code=2)
    print("PASS: key validation, caption boundaries, WAV package, H.264/AAC, silent portrait MP4, 48-frame VP9, 96000 samples, pause/cancel/resume")
