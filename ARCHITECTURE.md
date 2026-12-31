# Engine notes

The application dispatches CLI commands before constructing any widgets. The editor launches that same executable as a headless render worker. It passes an immutable snapshot via a temporary project and receives JSON progress over stdout. A single pending preview future prevents an unbounded frame queue. Import and lazy thumbnail requests run in the background. A persistent child process per requesting thread returns bounded raw images. Loop checking is synchronous.

The core uses Qt Core and Gui value types. Scene IDs reference shared artwork. Each named route owns its ordered list of step placements. The child is the next step, or the first step for the final portal in loop mode. This compact representation allows branching by duplicating routes. The original examples retain the version 1 format to exercise migration. It differs from the illustrative graph schema in the original brief.

Frame n samples n/fps seconds. The compiled route uses normalized playback progress and cubic Hermite interpolation in log scale with shared join tangents. Holds bring the tangent to zero. Ping-pong reverses at half time. A local placement translates by the normalized top left in canvas pixels and scales uniformly. Qt uses row-vector composition, so placement * camera is the child transform. At full travel it becomes identity. The next step starts in its own coordinate system.

The renderer intersects transformed apertures, selects mip levels and samples visible tiles. Sources larger than 2048 pixels on either axis generate temporary 512-pixel raw tiles with one-pixel gutters. Each renderer has a 128 MiB LRU plus vector data and transient allocations. Total resident memory can exceed this cap. Normal-orientation JPEGs over 32 MP use regional reads up to 256 MP. Other raster sources require an initial decode. Tile scratch uses a 1 GiB budget per renderer. Qt handles premultiplied artwork and rasterizes vectors. Layer grading and transition blending use linear light. Qt handles source compositing. Output targets sRGB.

Project saves use QSaveFile and a previous-good copy. Portable archives use a flat allowlist of content-hash filenames, a single JSON manifest and temporary extraction before publication. The loader rejects escaping paths, links, duplicates, overlarge entries and references outside the package. Editable projects intentionally support external files. Treat them as trusted input.

## Schema 2

Schema 1 loads with empty new tracks. First save over a schema 1 manifest retains a .v1.bak file. The regular .bak tracks the previous save.

- Each route step has a keys array of up to 128 entries. Each entry is [move fraction, horizontal offset, vertical offset, zoom stops, rotation degrees]. Fractions increase strictly between zero and one. Offsets use canvas fractions. Endpoints have neutral offsets.
- The captions array contains text, first (inclusive frame), last (exclusive frame), height and y (fractions of canvas height). The shared renderer uses the local font system.
- The audio object is empty or contains uri, sha256, trim, delay, gain and fade. Timing uses seconds and gain uses dB. Packaging copies the WAV by hash. WebM encodes 48 kHz Opus, padded or trimmed to the project duration.

## Narration preview

A single background worker loads and verifies a bounded WAV snapshot, computes 4096 peak bins and returns immutable PCM to the editor. The audio callback reads that snapshot without file access, generates stereo float frames at 48 kHz and reports the current block position through an atomic counter. The editor derives frames from this clock, skipping visual frames as needed. Linear interpolation and device buffering can differ from FFmpeg export. If callbacks stop for 750 ms, the visual timer takes over. Stopping joins the device before releasing the clip. Preview mute and volume stay outside project data.

## Portal alignment

The editor isolates two consecutive scenes using the preview worker and keeps grading, overlays and fit. A bounded background job compares normalized luminance blocks via summed-area tables. It retains up to 16 separate location and scale candidates, then refines their normalized correlation on a 960-square grid. Flat images, correlations below 0.82 and distinct alternatives within 0.045 of the best score are rejected. At least 20 detailed patches, 35% of those tested and three image quadrants must support the result. These are heuristic gates for upright crops. They are uncalibrated on field photography.

Overlay and difference show full canvases before masking. Midpoint preview uses the shared renderer on the pair in isolation. The suggested feather is 4.5% of the portal's shorter side, clamped to 1–96 project pixels. Approval updates the selected step through the normal undo stack. No match data is persisted separately. Automatic warping and color changes are outside this tool.

## Schema 3

A route step may carry a quad of four normalized [x, y] pairs in clockwise order from top left. Its homography overrides x, y and scale, which remain the rectangle fallback. The camera inverts a moving quadrilateral with logarithmic zoom based on the square root of area. Endpoints cancel the child transform exactly. The editor solves four matching point pairs and stores the resulting corners. Validation rejects crossings, steep projections and areas outside 0.04–90.25% of the parent.

Optional seamStops stores three RGB log2 gains within ±0.75. Matching samples the aperture border on a 64×64 grid, rejects clipped or inconsistent channels and requires at least two reliable channels. Gains adjust the incoming scene in linear light and smoothly reach zero at handoff. They are fixed until the editor recalculates them. Projects without either field serialize as schema 2. The first 2-to-3 save keeps project.json.v2.bak alongside the rolling backup.

## Guided registration

An isolated parent is rectified through the seed placement at 192 and 384 square analysis pixels. Each of 100 grid cells contributes at most one corner using the gradient structure tensor. Normalized patch correlation searches ±22 and ±6 pixels respectively, discarding ambiguous peaks. Deterministic four-point RANSAC estimates a homography, then a least-squares fit uses the consensus. Each pass requires at least 12 inliers, at least half the candidates, all four quadrants and mean residual at most 1.25 analysis pixels. The existing portal validator checks the result. Only accepted corners and color settings enter schema 3.

Edge diagnostics share the color estimator's border sampling. They measure mean absolute sRGB channel differences across all sampled locations before and after applying the draft linear gains. Diagnostic overlays stay out of the render pipeline.

## Playback and display

The editor owns a 96 MiB least-recently-used cache of completed timeline images. Its keys use project revision, frame and resolution. The worker records file size and timestamp for artwork, overlays and portal destinations along up to 256 nested levels and verifies them after rendering. Cache hits check those revisions again. Portal-edit views bypass the timeline cache. Changing a project or quality setting clears the entries and invalidates in-flight work.

The UI keeps one render request outstanding. When playback has no pending demand the worker may fill the next two timeline slots, wrapping only on repeating routes. Speculative images wait for the timeline clock. Adaptive resolution uses the project frame interval. Each renderer retains up to 16 parsed SVG renderers in its own thread. A separate 128 MiB raster cache remains per renderer.

An optional QOpenGLWidget presents the preview using the same canvas drawing routine as the CPU path. Hardware support depends on the driver. OpenGL is excluded from offscreen tests and headless encoding. There is no project format change.

## Creation and batch export

Automatic journeys compare adjacent isolated scene renders at a 960-pixel long edge. If the crop matcher rejects a pair, a center-weighted local RGB gradient score selects a 32% portal. Protected transitions pass through unchanged. The new active route references existing scenes.

Expansion renders one isolated scene into a centered 75% inset. For each direction a regularized linear predictor estimates the continuation of luminance gradients. A seeded nearest-neighbor search scores 64 candidate patches using a four-pixel overlap and adjacent strip continuity. The editor quilts the borders in 16-pixel strips and publishes a PNG under a new name. The inserted step leads back into the original scene. All operations use existing schema fields.

A batch validates route and preset choices before creating a new directory. Each job uses the normal render pipeline and an immutable project snapshot with the corresponding route active. Numeric route IDs keep user-supplied names out of paths. An atomic JSON report records progress. The queue stops on errors and cooperative cancellation.

## Schema 4 and template version 1

Caption effect defaults to Static. Fade, Rise, Pop and Reveal trigger schema 4 serialization. The entrance and exit envelopes use smoothstep over at most 0.4 seconds each, shortened for short captions. The interval still excludes the end frame. Older schemas retain their existing output when no caption uses an effect. The first save to a higher schema keeps a versioned backup of the previous manifest.

The graph plots camera-key offsets against normalized move progress. Its cubic control points reproduce the renderer's smoothstep interpolation. Preview locates the corresponding project frame using the compiled route, including holds and direction. Presets expand to ordinary editable keys and blend settings.

An .ozt JSON document has omegaTemplate set to 1, width, height, fps, seconds, mode, moves and captions. Each move uses the project step representation without a scene reference or seam gains. Applying a template assigns scene IDs by position from the destination route and validates all routes with the proposed global settings. It never resolves paths supplied by the template.

## Scene grading and frame output

A non-neutral scene stores a grade object in schema 5. Required numeric fields are contrast and saturation (0–2) and gamma (0.25–4). All neutral values are 1. The renderer builds channel tables for linear exposure, warmth, seam gain, sRGB encoding, contrast around 0.5 and inverse gamma. Saturation interpolates from Rec. 709 luma. Grading precedes the active transition and excludes captions. Route templates preserve the destination scene grades.

The timeline caches artwork without titles. The canvas and exporter call the same caption painter with the displayed frame index. Draft JPEGs use separate revision and reduction keys in the raster cache. Only unrotated EXIF orientation and affine views at half scale or below qualify. The full preview and export bypass draft entries.

One asynchronous PNG writer receives a finished image by value. The main thread joins it before dispatching the next image, recording a pause, or encoding video. Only the main thread updates the manifest. Movie intermediates favor quicker lossless compression and may consume more disk space.

## Two-track audio and preview layers

Schema 6 adds optional audio.second with the same uri, sha256, trim, delay, gain and fade fields as the first track. Without a second track the writer chooses the lowest applicable existing schema. Both files are hashed and packaged independently. The sample clock is absolute at 48 kHz. The preview adds stereo samples before monitor gain and clamping. Movie exports with two tracks stream the same sum into a temporary signed 16-bit stereo WAV in blocks of 4096 frames. Peak bins sum magnitudes and can overestimate simultaneous peaks.

The image-worker-gl process owns its Qt context on its main thread. An OpenGL paint device renders the same layer callback into a framebuffer with a stencil attachment for clipped artwork. Readback feeds the existing CPU blending, grading and transition code. Renderer changes invalidate the timeline cache. Failure starts a fresh CPU preview request. Caption timing and mask tools write existing integer frame intervals and normalized polygon vertices.

## Schema 7 and rendering

A nonzero shutter (90, 180 or 360 degrees) or video object selects schema 7. The video stores uri, sha256, first (inclusive), last (exclusive), source trim in seconds, normalized center x/y, fit scale (0.05–1) and opacity (0–1). Project timing governs video playback independently of the camera direction. The local FFmpeg process produces BGRA frames at project fps with no audio. It restarts after a backwards seek or change of source, resolution, trim, scale or duration. Decoding is limited to the placed interval. Source rotation tags are ignored.

The shared renderer averages four subframe poses before adding video and captions. Proxy playback omits the temporal pass and invalidates the cache on pause. OpenGL exports probe the first frame through the isolated worker. The checkpoint identity includes the effective backend. Video encoding remains software-based.

## Layered video in 2.2

Schema 8 replaces schema 7's single video object with a clips array ordered back to front. Each of up to four entries retains the source URI, digest, first frame (inclusive), last frame (exclusive), trim in seconds, x, y, scale and opacity. Cut requires transitionFrames zero. Fade, Wipe, Zoom and Slide require a positive integer transitionFrames no greater than half the interval, applied at each end. The effect field holds the case-sensitive name. A single Cut clip still saves in schema 7.

Each layer has its own reader. Preview workers retain up to 12 MiB of decoded frames per reader for short reverse seeks. Packages deduplicate identical video assets. Recent project paths live in local settings outside the manifest.

## Video motion in 2.3

Any clip with motion selects schema 9. Other projects retain their earlier schema. The optional motion array on a clip contains 1–100 objects with strictly increasing integer percent values from 1 through 100 and normalized x, y, scale and opacity in the same ranges as the base layer. The base pose is at 0%. The first and final included frames map to 0% and 100%. A one-frame clip uses its base pose. Each segment interpolates with cubic smoothstep. The last pose holds. Entrance and exit effects apply after pose evaluation.

One sequential decoder per active layer uses the largest fit requested by its base or keys. The compositor rescales that image for the current pose. Preview lookahead ranges from two through six frames based on pixel count. Speculative frames enter the bounded cache without being displayed ahead of the clock.

## Video easing in 2.4

Schema 10 adds the optional curve string on a video motion key. A missing field means Smooth (cubic smoothstep), preserving schema 9 playback. Linear, Ease in (quadratic), Ease out (inverse quadratic) and Hold (step on arrival) apply to the incoming segment across center, fit and opacity. Only non-default curves require schema 10. Canvas placement updates the base or an exact percentage key and preserves existing curve and opacity. Dragging a key clamps it between its neighbours.

The assets thread decodes the first trimmed frame into a 128 × 72 bounding box. The editor caches up to 24 source thumbnails by path, digest, trim and file metadata. Thumbnail failures leave the filename visible.

## Video appearance in 2.5

Non-default video appearance selects schema 11. The optional appearance object on each clip accepts the following fields. Omitted values use the defaults. Older schemas reject the object.

| Field | Range or choices | Default |
|---|---|---|
| rotation | −180 to 180 degrees clockwise | 0 |
| left, right, top, bottom | nonnegative source fractions, at most 0.95 combined per axis | 0 |
| mask | None, Ellipse, Rounded, Diamond | None |
| blend | Normal, Multiply, Screen, Overlay, Darken, Lighten, Difference | Normal |
| exposure | −4 to 4 stops | 0 |
| warmth | −1 to 1 | 0 |
| gamma | 0.25 to 4 | 1 |
| contrast, saturation | 0 to 3 | 1 |

Scene and video grading share a lookup table implementation. The decoded layer is graded on a detached image when necessary. The crop retains pixel scale and is centered on the animated pose. Rotation is about that center. Wipe and mask paths intersect in the rotated coordinate system. Slide travel accounts for the rotated bounds. Blend and opacity apply before captions. The canvas displays the cropped, rotated placement before transitions.

## Video motion and mattes in 2.6

Schema 12 adds optional spin to motion keys. The signed degree offset ranges from −1440 to 1440 and starts at zero. It uses the incoming key curve without wrapping. The compositor adds the result to the base rotation. Zero offsets and default matte controls retain earlier schemas.

The appearance object supports Polygon with 3–64 normalized coordinate pairs in polygon. Coordinates are relative to the cropped rectangle before rotation. Feather ranges from 0 to 0.5 of the shorter cropped side. The renderer rasterizes the shape in source space and uses a two-pass chamfer distance and smoothstep for inward falloff.

An optional keyColor string uses #RRGGBB. Tolerance and softness each range from 0 to 1 and default to 0.18 and 0.08. These fields use lowercase names in JSON. The normalized Euclidean distance in decoded RGB controls alpha before grading. The key and feather multiply, and the graded image uses premultiplied alpha before blending.

A local .ozlook preset is a JSON object containing omegaAppearance (integer 1) and appearance. Reads are limited to 64 KiB. The editor uses the same validation as a schema 12 project and writes atomically. Loaded settings are embedded in the clip.

## Animated video masks and spill in 2.7

Schema 13 adds optional appearance fields maskKeys and spill. The base polygon is the 0% pose. A nonempty maskKeys array contains up to 16 objects, each with a strictly increasing integer percent in 1–100 and points in the same format, count and vertex order as polygon. The editor and compositor interpolate corresponding normalized vertices linearly at the same clip time and hold after the last key. Stored poses are checked individually. Self-intersections between poses remain possible.

Spill is in [0, 1] and requires a key color when nonzero. The renderer attenuates the component of graded chroma aligned with the key hue near the source RGB tolerance boundary. The matte remains unchanged. The eyedropper reads a cropped, scaled midpoint frame before grading.

Version 2 .ozlook files use schema 13 appearance fields. Older features still save version 1. The read limit is 128 KiB. Named presets are stored per user in the AppearanceLibrary group of Omega/InfiniteZoom settings. Applying a preset copies its values into the clip.

## Mask tracking and schema 14

The tracker samples grayscale texture within the selected pose on a cropped proxy bounded by 320 × 240. Existing keys through the selected pose form a fixed prefix. Each new frame searches ten pixels per axis around the previous translation. Poor matches trigger a wider search at three-pixel intervals and a local refinement. Three successive passes refine translation, angle and uniform scale about the anchor bounds in pixel space. The template stays fixed to the selected frame. Scale is limited to 0.45–2.2 times the anchor size. Candidates that leave the crop are rejected.

The worker returns the prefix plus new poses within the original 16-key budget. Cancellation and errors discard the result. The editor confirms replacement of later poses and keeps all edits local until accepted. The result uses ordinary schema 13 polygon keys and requires no model or new runtime dependency.

Schema 14 adds optional boolean inverted (true requires a mask) and featherKeys to clip appearance. A nonempty array holds up to 16 entries with strictly increasing integer percent values from 1 to 100 and feather values from 0 to 0.5. Interpolation starts at the base feather at 0% and holds after the last key. Inversion complements the shape within the cropped rectangle. These features select .ozlook version 3. Other styles retain the earlier format when possible.

## Multiple masks in schema 15

The original appearance fields define the base. An optional extraMasks array holds one to three additional masks in processing order. A stack requires an explicit shape on every mask. Each additional entry requires an operation (Add, Subtract or Intersect) and a mask shape. Optional polygon, maskKeys, inverted, feather and featherKeys follow schema 14 rules. Nested stacks and non-mask properties are rejected. The editor evaluates each mask at the same clip percentage with its own key data.

Each shape produces a cropped alpha plane after inversion and inward feathering. For normalized accumulated coverage A and incoming coverage B, Add uses max(A,B), Subtract uses A × (1 − B) and Intersect uses min(A,B). Chroma key and clip opacity apply to the combined coverage. The canvas outline shows the corresponding hard geometry. Projects with no additional masks keep their prior schema selection. Stacked .ozlook presets use version 4. The reader accepts up to 512 KiB.

## Bézier masks in schema 16

Base and additional masks accept optional expansion in the range −0.25 to 0.25. The offset is a fraction of the shorter crop dimension. A round-join stroke of twice the offset magnitude is united with or subtracted from the contour, clipped to the crop, then inverted if selected. Feathering and combination use that result. Large contractions can empty a mask.

For Polygon, optional handles is an array with one pair of numbers per anchor, each in [−1, 1]. In normalized coordinates let v join the preceding anchor to the following one. The outgoing tangent offset is the first coefficient times v plus the second times v rotated 90 degrees. The incoming offset is its negative. A zero pair makes a corner. Smooth all sets each pair to [1/6, 0]. Coefficients are shared by all poses and evaluated against the interpolated anchors. Cubic curves may cross between anchors. The editor validates the anchor polygon and clips the resulting shape to the crop.

Projects use schema 16 and appearance files use version 5 when any mask uses handles or a nonzero expansion. Earlier features retain their previous schema selection.

## Advanced masks in schema 17

Base and additional masks support an optional incoming array in the same local coordinates as handles. Without it the incoming control mirrors the outgoing control. A handleKeys array contains strictly increasing percent values matching existing polygon poses, each with controls containing all outgoing pairs followed by all incoming pairs. Coefficients interpolate linearly from the base through the keyed poses and hold after the last key. Absent base controls represent straight edges.

maskOpacity defaults to 1. Optional opacityKeys holds up to 16 increasing percent and opacity pairs, interpolated linearly and held at the end. Opacity in [0,1] multiplies the individual shape coverage before combination. Optional featherRamp contains a boolean vertical and an end fraction in [0,0.5]. Width varies linearly across the cropped source from the animated feather to the end fraction before video rotation. All these features require preset version 6. The preset reader accepts up to 1 MiB.

## Endless camera in schema 18

A non-default camera writes an optional top-level `endless` object. It contains integer `cycles` (1–12), boolean `outward`, normalized `x` and `y` (±0.25), `pulse` (0–2 stops), `roll` (±20 degrees), `parallax` (0–2) and `depth` (eight signed multipliers from −2 to 2 in overlay order). Projects without it retain one inward cycle with no added motion. Templates carry the same object.

Only Loop activates this transform. The route wraps fractional frame time, including negative shutter samples, and reverses phase for outward travel. Each cycle allocates its own holds. The camera uses sine and cosine for pan, sinusoidal roll, a constant safety crop and a cosine zoom envelope. Overlay displacement and scale are relative to the local scene before nesting. The project clock continues to drive timed media independently.

## Camera studio and local inference

A nonzero step `ramp` writes schema 19. Earlier projects default to zero. The allowed range is −1 to 1. Before Hermite interpolation, movement fraction t becomes t + 4 × ramp × t² × (1 − t)². This preserves endpoint velocities and keeps time strictly increasing. Both timeline markers and the camera preview invert the same curve by bisection. Camera lanes use normalized move position. The small preview maps it to the nearest frame of the first traversal.

The optimizer samples the first and last two proxy frames. Its score is mean boundary change plus absolute deviation from the mean of the two adjacent changes. It compares the current settings against three transitions and three duration weights for the final portal. The score estimates visual continuity. It ignores audio.

The depth worker normalizes RGB, runs a hash-checked Depth Anything V2 Small graph in local ONNX Runtime and rescales inverse depth using the 2nd and 98th percentiles. The cutout is feathered around the threshold. A flood fill from visible pixels approximates hidden background. A separate scene and route are packaged with the sources. The optional neural expansion mode fits four directional predictors to the source, each with four input gradients, eight tanh units and a luminance residual. Patch synthesis supplies the texture.

## Schema 20

A step may contain rig, an array of 13 finite normalized controls in Rig enum order. The camera projects each plane with the pinhole model and uses a sine-squared envelope to restore exact identity at every handoff. Focus blur is an approximation by resolution reduction. Angular jitter is a deterministic function of local travel. The OpenGL worker reuses texture-backed framebuffer objects under a nominal 96 MiB budget.

A five-value key optionally appends four incoming and four outgoing cubic control offsets, in pan X, pan Y, zoom and angle order. The normalized handle units scale to half the source extent, two stops and 180 degrees. Time control points are at thirds. Missing handles produce the previous smoothstep curve.

Each portals entry stores a scene ID, left, top and relative width. Side views are leaves. Templates exclude these project-specific links. A route can extend a selected destination by branching. Depth-aware source framing and segmentation share the bundled depth model. The inpainting step reflects valid samples across the nearest mask boundary and falls back to edge extension.

## Schema 21

The 60 fps setting, a secondRoute or nonempty flight settings select schema 21. A flight has separate eye and aim arrays. Each point stores a unique integer time from 1 to 999 per thousand of local travel, then normalized XYZ components from −1 to 1. Up to 64 points per path are interpolated with smoothstep and return to neutral at endpoints. The effects array follows Flight enum order. The first three channels are signed and the remaining channels range from zero to one. Secondary routes share project time and compose before the clip and caption pass. Cached frames depend on both branches.

Portal traversal stops when the projected width or height falls below a pixel, clipping becomes empty, or a complete repeated cycle no longer reduces the projected extent. No fixed recursion count is used. The renderer rebases onto each active step. OpenGL composites artwork layers and the final timed media pass, with CPU work for image processing, depth, grading, effects and seam blending. Version 7 render checkpoint keys prevent reuse of older pixel results.

## Schema 22

Scenes may store planes, one array for each overlay in stacking order. Each contains 19 finite values in [−1,1]. Indices 0–9 control X and Y in canvas units, Z in 0.22 focal distances, pitch and yaw in 1.1 radians, roll in half turns, scale in 1.5 stops, horizontal and vertical travel and shadow opacity. The final nine values specify relief heights in row-major order on a 3×3 grid, in 0.125 focal distances. A zero array is neutral. Occlusion follows the layer stack. The renderer projects common vertices into four quads. It does not use a polygonal world or a z-buffer.

A step can include tracking as [curve, autofocus, dollyZoom]. The flow factor from 0 to 1 scales time-weighted Bézier tangents on both paths, with stationary endpoints. Autofocus takes the normalized target Z as the focus value. Dolly zoom adjusts focal length against camera displacement. The camera has a near limit and a minimum projection distance. These controls do not implement arbitrary geometry collision detection. Earlier files use zero and false. The parser rejects these extensions below schema 22. Templates include tracking and omit artwork plane transforms.

For supported active stacks, a GL worker retains two accumulation textures and one layer target. It blends linear RGB after unpremultiplying each layer. Small aperture kernels sample the source texture before blending. A CPU path handles wider blur and shadow passes. The final image crosses a process boundary for the editor or encoder.

## Direct streaming export (`--stream`) and parallel CPU rendering (`--jobs`)

For video presets (MP4, WebM, ProRes 422, 8K ProRes, Alpha 4444), passing `--stream` bypasses intermediate PNG checkpoint files and pipes rendered frames directly to FFmpeg's stdin as `rgb24` (opaque presets) or straight `rgba` (`alpha-4444`). The shared renderer, audio mixing, source-digest re-checks, cooperative pause/cancel signals, FFprobe stream/frame verification, and first/last seek checks remain identical. Because no PNG checkpoints are persisted, `--stream` is incompatible with `--resume` and image-sequence presets, and cleans up its temporary `.job` folder on cancellation or failure.

Within a single frame, pure-C++ scanline stages (`render/parallel.h`, `render/atmosphere.h`, `render/cpu.cpp`)—including aperture disk blur, lens distortion/squeeze warping, color grading, linear-light layer compositing on large layers, transition blending, and 4-sample motion-blur accumulation—dispatch rows across a lightweight C++20 thread pool (`OZ_RENDER_THREADS` overrides thread count) while keeping Qt `QPainter` and `QSvgRenderer` strictly single-threaded per process for bit-exact determinism.

During headless CPU exports (`!gpu`, no timed video clips, at least 8 frames, up to 3840 px), `app/cli.cpp` dispatches frames across a sliding window of up to 4 isolated `image-worker` processes (`--jobs 1..8`, each pinned to `OZ_RENDER_THREADS=1`). Workers cache the parsed `Project` and `Route` across requests and tag returned `QImage`s with `QColorSpace::SRgb`, producing byte-identical PNG output compared to `--jobs 1`.

## Modular `app/` layout

The desktop frontend is compiled as separate translation units (`main.cpp`, `canvas.cpp`, `timeline.cpp`, `controls.cpp`, `media_dialogs.cpp`, `alignreview.cpp`, `perspective.cpp`, `flight.cpp`, `optics.cpp`, `cinematic.cpp`, `editor.cpp`, `editor_ui.cpp`, `editor_tools.cpp`, `smoke.cpp`, `cli.cpp`) with thin declarations in matching headers, keeping project state in `core/` independent of Qt Widgets.
