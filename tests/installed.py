"""Run on disposable Windows x64 CI machines against the installed MSI."""
import argparse
import ctypes as ct
from ctypes import wintypes as win
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import time


class Limits(ct.Structure):
    # JOBOBJECT_EXTENDED_LIMIT_INFORMATION on Windows x64
    _fields_ = [
        ("process_time", ct.c_longlong), ("job_time", ct.c_longlong),
        ("flags", win.DWORD), ("working_min", ct.c_size_t), ("working_max", ct.c_size_t),
        ("processes", win.DWORD), ("affinity", ct.c_size_t), ("priority", win.DWORD),
        ("scheduling", win.DWORD), ("counters", ct.c_ulonglong * 6),
        ("process_memory", ct.c_size_t), ("job_memory", ct.c_size_t),
        ("peak_process", ct.c_size_t), ("peak_job", ct.c_size_t),
    ]


def limit_memory():
    # Assign this harness first so every worker inherits the limit from startup.
    if ct.sizeof(Limits) != 144:
        raise RuntimeError("Requires Windows x64 Python")
    kernel = ct.WinDLL("kernel32", use_last_error=True)
    kernel.CreateJobObjectW.argtypes = [ct.c_void_p, win.LPCWSTR]
    kernel.CreateJobObjectW.restype = win.HANDLE
    kernel.GetCurrentProcess.restype = win.HANDLE
    kernel.AssignProcessToJobObject.argtypes = [win.HANDLE, win.HANDLE]
    args = [win.HANDLE, ct.c_int, ct.POINTER(Limits), win.DWORD]
    kernel.SetInformationJobObject.argtypes = args
    kernel.QueryInformationJobObject.argtypes = args + [ct.POINTER(win.DWORD)]
    job = kernel.CreateJobObjectW(None, None)
    info = Limits()
    info.flags = 0x200  # JOB_OBJECT_LIMIT_JOB_MEMORY
    info.job_memory = 4 * 1024**3
    if not job or not kernel.SetInformationJobObject(job, 9, ct.byref(info), ct.sizeof(info)):
        raise ct.WinError(ct.get_last_error())
    if not kernel.AssignProcessToJobObject(job, kernel.GetCurrentProcess()):
        raise ct.WinError(ct.get_last_error())

    def peak():
        if not kernel.QueryInformationJobObject(job, 9, ct.byref(info), ct.sizeof(info), None):
            raise ct.WinError(ct.get_last_error())
        if not 0 < info.peak_job <= info.job_memory:
            raise RuntimeError("Invalid job memory measurement")
        return info.peak_job

    return peak


def seam(run, output):
    # Decode the two frames on either side of the loop with the shipped decoder.
    def pair(start):
        data = run("ffmpeg", "-v", "error", "-ss", str(start), "-i", output,
                   "-frames:v", "2", "-vf", "scale=320:180", "-pix_fmt", "rgb24",
                   "-f", "rawvideo", "-")
        n = 320 * 180 * 3
        if len(data) != 2 * n:
            raise ValueError("Expected two full RGB frames")
        return data[:n], data[n:]

    def difference(a, b):
        return sum(abs(x - y) for x, y in zip(a, b)) / len(a)

    first, second = pair(0)
    penultimate, last = pair(9.92)
    values = [difference(penultimate, last), difference(last, first), difference(first, second)]
    if not 0 < values[1] <= values[0] + values[2] + 0.5:
        raise ValueError(f"Loop discontinuity or duplicate endpoint: {values}")
    return values


def qualify(install, demo, evidence):
    evidence.mkdir(exist_ok=False)
    peak = limit_memory()
    env = {"SystemRoot": os.environ["SystemRoot"], "PATH": os.path.join(os.environ["SystemRoot"], "System32")}
    for key in ("TEMP", "TMP", "USERPROFILE", "APPDATA", "LOCALAPPDATA", "PROGRAMDATA", "WINDIR"):
        if key in os.environ:
            env[key] = os.environ[key]
    env["QT_SCALE_FACTOR"] = "1.5"
    frames = {"Journey": 900, "InfiniteBook": 300}[demo]
    with tempfile.TemporaryDirectory(prefix="Omega ") as scratch:
        def run(tool, *args):
            return subprocess.run([install / (tool + ".exe"), *args], cwd=scratch,
                                  env=env, stdout=subprocess.PIPE, timeout=900, check=True).stdout

        source = install / "examples" / (demo + ".ozm")
        project = Path(scratch) / "Test Ω 東京.ozm"
        run("omegazoom", "package", "--project", source, "--out", "copy.ozmp")
        run("omegazoom", "unpack", "--project", "copy.ozmp", "--out", project)
        manifest = project / "project.json"
        before = manifest.read_bytes()
        screenshot = evidence / "editor.png"
        run("omegazoom", project, "--smoke-test", screenshot)
        width, height = struct.unpack(">II", screenshot.read_bytes()[16:24])
        # Qt can shrink the window to the editor minimum on small runner desktops.
        if width < 910 * 1.5 or height < 630 * 1.5:
            raise ValueError(f"Unexpected scaled screenshot: {width} x {height}")
        container, codec = ("mp4", "h264") if demo == "Journey" else ("webm", "vp9")
        output = Path(scratch) / f"Export Ω.{container}"
        start = time.monotonic()
        progress = run("omegazoom", "render", "--project", project, "--preset", f"1080p-{container}",
                       "--out", output)
        elapsed = time.monotonic() - start
        (evidence / "progress.jsonl").write_bytes(progress)
        probe = json.loads(run("ffprobe", "-v", "error", "-count_frames", "-show_streams",
                               "-show_format", "-of", "json", output))
        stream = probe["streams"][0]
        actual = [stream[k] for k in ("codec_name", "width", "height", "r_frame_rate", "nb_read_frames")]
        if actual != [codec, 1920, 1080, "30/1", str(frames)]:
            raise ValueError(actual)
        duration = float(probe["format"]["duration"])
        if abs(duration - frames / 30) > 0.001:
            raise ValueError(duration)
        result = dict(demo=demo, codec=codec, frames=frames, seconds=duration, render_seconds=round(elapsed, 2),
                      screenshot=[width, height], sha256=hashlib.sha256(output.read_bytes()).hexdigest())
        if demo == "InfiniteBook":
            result["loop_rgb_differences"] = seam(run, output)
        if manifest.read_bytes() != before:
            raise RuntimeError("Project changed during test")
        result["peak_job_bytes"] = peak()
        report = json.dumps(result, indent=2)
        (evidence / "report.json").write_text(report)
        print(report, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("install", type=Path)
    parser.add_argument("demo", choices=["Journey", "InfiniteBook"])
    args = parser.parse_args()
    qualify(args.install.resolve(), args.demo, Path.cwd() / "evidence")
