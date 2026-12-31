# Motion recipes and scripting

Choose Journey → Apply motion recipe and select Arc.ozfx. A recipe edits the active route in one undoable operation. It cannot run code. Use a JSON object with omegaRecipe set to 1 and up to 128 operations. Each operation has a one-based step (0 selects every step) and a set object. Later operations may override earlier ones. The file size limit is 64 KiB. Invalid operations reject the entire edit.

| Controls | Values |
|---|---|
| panX, panY | −0.5 to 0.5 |
| rotation | −180 to 180 degrees |
| ramp, orbit, dolly, spiral, distortion, squeeze | −1 to 1 |
| aperture, curve, stabilize, fog, dust, rain, snow, rays, shade, bokeh | 0 to 1 |
| autofocus, dollyZoom | true or false |

Run from the installation folder with output in a writable directory.

```powershell
.\omegazoom.exe recipe --project examples\Orbit.ozm --recipe sdk\Arc.ozfx --out "$HOME\Arc.ozmp"
```

The optional Python wrapper needs a separate Python interpreter. Add sdk to your import path. The editor, recipes, CLI and rendering work without Python.

```python
from omega import Studio
app = Studio("omegazoom.exe")
app.apply("examples/Orbit.ozm", [{"step": 0, "set": {"orbit": .35}}], "Flight.ozmp")
app.run("unpack", "Flight.ozmp", "--out", "Flight.ozm")
app.render("Flight.ozm", "Flight.mov")
# Pass stream=True to pipe frames directly into FFmpeg without PNG checkpoints,
# and optionally jobs=4 to control parallel CPU worker processes:
app.render("Flight.ozm", "Flight-stream.mov", stream=True, jobs=4)
```
