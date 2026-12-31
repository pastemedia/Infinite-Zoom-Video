"""Verify direct FFmpeg streaming export (--stream), parity, rejection rules and cancellation."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import wave
import hashlib

exe = Path(sys.argv[1]).resolve()


def run(*args, code=0):
    r = subprocess.run([exe, *args], capture_output=True, text=True, timeout=180)
    assert r.returncode == code, (args, r.returncode, r.stdout[-400:], r.stderr[-600:])
    return r


def probe(path):
    out = subprocess.check_output(
        ["ffprobe", "-v", "error", "-count_frames", "-show_streams", "-of", "json", path]
    )
    return json.loads(out)["streams"]


with tempfile.TemporaryDirectory() as td:
    root = Path(td)
    proj = root / "project.ozm"
    shutil.copytree("examples/Window.ozm", proj)
    manifest = proj / "project.json"
    data = json.loads(manifest.read_text())
    data.update(schemaVersion=3, seconds=1, fps=24, width=384, height=216)
    for step in data["routes"]["main"]:
        step["keys"] = []
    data["captions"] = [dict(first=2, last=20, text="Stream Test", height=0.07, y=0.82)]
    audio = proj / "voice.wav"
    with wave.open(str(audio), "wb") as w:
        w.setparams((1, 2, 48000, 0, "NONE", "not compressed"))
        w.writeframes(bytes(2 * 48000))
    data["audio"] = dict(
        uri=audio.name,
        sha256=hashlib.sha256(audio.read_bytes()).hexdigest(),
        delay=0.1,
        fade=0.05,
        gain=-3,
    )
    manifest.write_text(json.dumps(data))

    # Verify instant CLI metadata flags.
    ver = run("--version")
    assert "Omega Infinite Zoom Studio" in ver.stdout
    hlp = run("--help")
    assert "--stream" in hlp.stdout and "--jobs" in hlp.stdout

    # Reject invalid flag combinations and --jobs bounds.
    run("render", "--project", proj, "--preset", "png-sequence", "--out", root / "seq", "--stream", code=4)
    run("render", "--project", proj, "--preset", "720p-mp4", "--out", root / "bad.mp4", "--stream", "--resume", code=2)
    run("render", "--project", proj, "--preset", "720p-mp4", "--out", root / "j0.mp4", "--stream", "--jobs", "0", code=2)
    run("render", "--project", proj, "--preset", "720p-mp4", "--out", root / "j9.mp4", "--stream", "--jobs", "9", code=2)

    # Confirm byte-exact PNG parity between single-worker and multi-worker CPU export.
    seq1 = root / "seq_j1"
    seq4 = root / "seq_j4"
    run("render", "--project", proj, "--preset", "png-sequence", "--out", seq1, "--jobs", "1")
    run("render", "--project", proj, "--preset", "png-sequence", "--out", seq4, "--jobs", "4")
    f1 = sorted(seq1.glob("*.png"))
    f4 = sorted(seq4.glob("*.png"))
    assert len(f1) == len(f4) == 24
    for a, b in zip(f1, f4):
        assert a.read_bytes() == b.read_bytes(), f"PNG mismatch between --jobs 1 and --jobs 4 on {a.name}"

    # Stream H.264/AAC MP4 and verify output matches PNG-checkpointed render.
    mp4_stream = root / "stream.mp4"
    mp4_png = root / "png.mp4"
    res = run("render", "--project", proj, "--preset", "720p-mp4", "--out", mp4_stream, "--stream")
    summary = json.loads(res.stdout.strip().splitlines()[-1])
    assert summary.get("stream") is True and mp4_stream.exists()
    assert not (root / "stream.mp4.job").exists()

    run("render", "--project", proj, "--preset", "720p-mp4", "--out", mp4_png)
    s_stream = probe(mp4_stream)
    s_png = probe(mp4_png)
    assert s_stream[0]["codec_name"] == "h264" and s_stream[0]["nb_read_frames"] == "24"
    assert s_stream[1]["codec_name"] == "aac" and s_stream[1]["sample_rate"] == "48000"
    assert s_stream[0]["width"] == s_png[0]["width"] and s_stream[0]["height"] == s_png[0]["height"]

    # Decode frame 10 from both MP4s and confirm near-exact pixel match.
    raw_a = subprocess.check_output(
        ["ffmpeg", "-v", "error", "-i", mp4_stream, "-vf", "select=eq(n\\,10)", "-vframes", "1", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"]
    )
    raw_b = subprocess.check_output(
        ["ffmpeg", "-v", "error", "-i", mp4_png, "-vf", "select=eq(n\\,10)", "-vframes", "1", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"]
    )
    assert len(raw_a) == len(raw_b) and len(raw_a) > 0
    mae = sum(abs(a - b) for a, b in zip(raw_a, raw_b)) / len(raw_a)
    assert mae < 1.0, f"Stream vs PNG MAE too high: {mae}"

    # Stream WebM/Opus and ProRes 4444 alpha.
    webm_stream = root / "stream.webm"
    run("render", "--project", proj, "--preset", "720p-webm", "--out", webm_stream, "--stream")
    ws = probe(webm_stream)
    assert ws[0]["codec_name"] == "vp9" and ws[0]["nb_read_frames"] == "24" and ws[1]["codec_name"] == "opus"

    alpha_mov = root / "alpha.mov"
    run("render", "--project", proj, "--preset", "alpha-4444", "--out", alpha_mov, "--stream")
    ms = probe(alpha_mov)
    assert ms[0]["codec_name"] == "prores" and ms[0]["pix_fmt"].startswith("yuva444p") and ms[0]["nb_read_frames"] == "24"

    # Pause & cancel mid-stream, verifying clean teardown and retryability to same path.
    ctrl = root / "control"
    ctrl.write_text("pause")
    cancelled_out = root / "cancelled.mp4"
    p = subprocess.Popen(
        [exe, "render", "--project", proj, "--preset", "720p-mp4", "--out", cancelled_out, "--stream", "--control", ctrl],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    paused_seen = False
    for line in p.stdout:
        if json.loads(line).get("stage") == "paused":
            paused_seen = True
            ctrl.write_text("cancel")
            break
    assert paused_seen and p.wait(timeout=20) == 5
    assert not cancelled_out.exists() and not (root / "cancelled.mp4.job").exists()
    ctrl.write_text("run")
    run("render", "--project", proj, "--preset", "720p-mp4", "--out", cancelled_out, "--stream", "--control", ctrl)
    assert cancelled_out.exists()

    # Batch with --stream across mixed PNG + video presets.
    batch_dir = root / "batch"
    run("batch", "--project", proj, "--presets", "png-sequence,720p-mp4", "--out", batch_dir, "--stream")
    jobs = json.loads((batch_dir / "batch.json").read_text())
    assert len(jobs) == 2 and all(j["status"] == "complete" for j in jobs)

print("PASS: direct FFmpeg streaming (--stream) for MP4/WebM/ProRes-alpha, parity, cancel/retry, and batch")
