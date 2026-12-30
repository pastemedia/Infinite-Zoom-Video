"""Round-trip the creation tools and exercise sequential export with two routes."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

exe = Path(sys.argv[1]).resolve()


def run(*args, code=0):
    p = subprocess.run([exe, *args], capture_output=True, timeout=120)
    assert p.returncode == code, (args, p.returncode, p.stderr[-600:])
    return p.stdout


with tempfile.TemporaryDirectory() as td:
    root = Path(td)
    source = root / "source.ozm"
    shutil.copytree("examples/Canal.ozm", source)
    manifest = source / "project.json"
    original = manifest.read_bytes()
    archive = root / "journey.ozmp"
    report = json.loads(run("journey", "--project", source, "--out", archive))
    assert report["aligned"] == 1
    run("journey", "--project", source, "--out", archive, code=2)
    copy = root / "copy.ozm"
    run("unpack", "--project", archive, "--out", copy)
    project = copy / "project.json"
    data = json.loads(project.read_text())
    assert data["active"] == "Automatic"
    assert data["routes"]["main"][0]["x"] == .21
    assert abs(data["routes"]["Automatic"][0]["x"] - .30) < .005
    data.update(width=320, height=180, seconds=1, fps=24)
    data["routes"]["../elsewhere"] = data["routes"].pop("main")
    project.write_text(json.dumps(data))
    dest = root / "batch output"
    args = ["batch", "--project", copy, "--out", dest, "--all-routes", "--presets"]
    run(*args, "png-sequence,missing", code=2)
    run(*args, "png-sequence,png-sequence", code=2)
    assert not dest.exists()
    run(*args, "png-sequence,720p-mp4")
    jobs = json.loads((dest / "batch.json").read_text())
    assert len(jobs) == 4 and all(j["status"] == "complete" for j in jobs)
    for job in jobs:
        path = dest / job["file"]
        assert path.parent == dest
        if path.is_dir():
            assert len(list(path.glob("*.png"))) == 24
        else:
            assert path.stat().st_size > 1000
    run(*args, "png-sequence", code=6)
    control = root / "control"
    control.write_text("pause")
    paused = root / "paused"
    process = subprocess.Popen([exe, "batch", "--project", copy, "--out", paused,
                                "--presets", "png-sequence", "--all-routes", "--control", control],
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    try:
        for _ in range(300):
            if list(paused.glob("*.job/manifest.json")):
                break
            time.sleep(.05)
        else:
            raise AssertionError("No checkpoint")
        control.write_text("cancel")
        assert process.wait(10) == 5
        jobs = json.loads((paused / "batch.json").read_text())
        assert [job["status"] for job in jobs] == ["cancelled", "pending"]
    finally:
        if process.poll() is None:
            process.kill()
            process.wait()
    expanded = root / "expanded.ozmp"
    run("expand", "--project", copy, "--step", "3", "--out", expanded, code=2)
    run("expand", "--project", copy, "--step", "1", "--out", expanded)
    outer = root / "expanded.ozm"
    run("unpack", "--project", expanded, "--out", outer)
    run("validate", "--project", outer)
    result = json.loads((outer / "project.json").read_text())
    assert len(result["routes"]["Expanded"]) == 3 and len(list(outer.glob("*.png"))) == 1
    assert manifest.read_bytes() == original
    print("PASS: generation, expansion, four batch outputs, cancellation and source preservation")
