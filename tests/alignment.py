"""Check the public alignment command without editing any input files."""
from pathlib import Path
import json
import os
import shutil
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()


def align(folder, step=1, expected=0):
    result = subprocess.run([exe, "align", "--project", folder, "--step", str(step)],
                            capture_output=True, timeout=30)
    assert result.returncode == expected, (result.stdout, result.stderr)
    if not expected:
        return json.loads(result.stdout)


def known(proposal):
    assert proposal["accepted"] and proposal["quadrants"] == 4, proposal
    assert proposal["inliers"] >= 20
    for key, value in (("x", .3), ("y", .2), ("scale", .4)):
        assert abs(proposal[key] - value) <= .003, proposal


with tempfile.TemporaryDirectory() as temp:
    folder = Path(temp) / "Canal Ω.ozm"
    shutil.copytree("examples/Canal.ozm", folder)
    path = folder / "project.json"
    before = {f.name: f.read_bytes() for f in folder.iterdir()}
    known(align(folder))
    align(folder, 0, 2)
    align(folder, 2, 2)
    reject = align("examples/Journey.ozm")
    assert not reject["accepted"] and reject["reason"] and "scale" not in reject
    shot = Path(temp) / "review.png"
    subprocess.run([exe, folder, "--alignment-test", shot], check=True,
                   env=dict(os.environ, QT_QPA_PLATFORM="offscreen"), timeout=30)
    assert shot.read_bytes().startswith(b"\x89PNG")
    assert before == {f.name: f.read_bytes() for f in folder.iterdir()}
    p = json.loads(path.read_bytes())
    p["mode"] = "Loop"
    p["routes"]["main"].reverse()
    p["scenes"][1]["exposure"] = -.35
    path.write_text(json.dumps(p))
    known(align(folder, 2))
    svg = folder / "Bridges.svg"
    svg.write_bytes(svg.read_bytes()+b"\n")
    align(folder, 2, 3)
    print("PASS: known crop, loop closure, exposure, rejection, editor review, source integrity")
