# Omega Infinite Zoom Studio

Native C++20 / Qt 6 development build. Create an endless loop or a one-way camera journey through nested artwork, preview the result and render offline. This repository contains the editor, command-line worker, tests, original examples, Windows CI configuration and Windows installer source. It is pre-release software. See [verification](BENCHMARKS.md) and [remaining release work](ROADMAP.md).

## Windows x64

The 6.0.1 maintenance build includes faster aperture blur and polygon feathering, more precise motion blur cache checks and safer project history. See the [audit and measurements](docs/AUDIT-6.0.1.md).

### Published 6.0.0 installer

**Windows users** Install 6.0.0 directly over 2.8.0 if the earlier editor failed to launch.

[Download the offline MSI](https://github.com/pastemedia/Infinite-Zoom-Video/raw/refs/heads/windows-x64/OmegaZoom-6.0.0-Windows-x64.msi) and [its SHA-256 checksum](https://github.com/pastemedia/Infinite-Zoom-Video/blob/windows-x64/OmegaZoom-6.0.0-Windows-x64.msi.sha256). Verify with Get-FileHash in PowerShell. Double-click the MSI and open **Omega Infinite Zoom Studio** from Start. The installer is per-user and unsigned. Windows may show an unknown publisher warning. It includes Qt, image codecs, runtime DLLs, FFmpeg, FFprobe, DejaVu Sans Bold for captions and seven demo projects. No additional downloads or setup are required.

For a silent install use `msiexec /i OmegaZoom-6.0.0-Windows-x64.msi /qn`. Personal projects should be saved outside the installation folder. Back up existing projects before upgrading.

## What's new in 6.0

Open the Orbit demo, press Ctrl+Shift+L and choose **Spatial paths**. Drag the colored axis tips to move the camera or its target. Set Bézier flow above zero for smooth travel through keys. Alt+Left and Alt+Right seek motion keys. Filter the motion library, then click a tile or drag it to the drop zone.

- **Journey** includes depth separation into 2–9 total planes, perspective bridges, motion recipes and project history. In Layer stack select an overlay and open **Plane & mesh** for perspective, travel, shadow and a nine-point relief grid. Overlay order controls occlusion.
- **View → Workspaces** offers three starting layouts and three saved slots. **Help → Benchmark preview** times eight samples after warming each backend. OpenGL can blend foreground layers in linear light using a shared texture stack. Large blur, shadows, nested portals, grading and 8K still require CPU work.
- **Export** adds prores-422 at project size, 8k-prores at the 8K sequence dimensions, and alpha-4444 for transparent titles and timed video layers at project size. The alpha profile excludes scene artwork. It requires captions or timed clips. The image sources remain 8-bit. Leave room for both the PNG scratch sequence and the movie.
- The [illustrated handbook](docs/Handbook.html) is available offline from Help. [Motion scripting](sdk/README.md) includes a data-only recipe example and optional Python bindings.

## Camera and journey basics

Choose **Start a guided project** on the welcome screen, or load Endless and press **Ctrl+Shift+L**.

- **Spatial paths** has independent Camera and Target tracks. Scrub to a time, click to insert a point, then drag it. Front controls XY, Top controls XZ and Side controls ZY. Perspective shows the direction guide and draggable axes. The rig moves over artwork planes with optional perspective relief. It does not import meshes. Use the camera preview to inspect the actual crop and parallax.
- **Motion library** offers 59 animated choices and a reset. **Bézier graph** can move a group by time range. The linked channels retain their original spacing.
- **Lens & weather** includes spiral, lens distortion, anamorphic stretch, shake damping, fog, rain, snow, dust, shafts of light and moving shade. Aperture disk uses the focus and aperture settings in the 3D camera tab. Motion and effects return to neutral at scene boundaries.
- The left toolbar opens projects, camera controls, one-click endless loops, route connections, the layer stack, checks and queued exports. Drag from one node in **Route map** to another to build a connected route. **Journey → Split-screen cameras** combines the current route on the left with another on the right. Each view uses the middle half of its frame. Captions and video overlays span the whole output.
- **Three-plane photo** uses local inference to create a background and two cutouts. **Select or remove subject** offers 20 categories, plus any detected object. Correct the mask before saving. Removal reconstructs hidden regions from nearby textures and may leave artifacts. **Generate intermediate scene** inserts a depth-guided blend of the parent crop and neural extension of the next scene. Use an upright rectangular or perspective portal without a custom mask. These tools write new packages and preserve the source artwork.
- Select **60** under FPS before adding timed media. **8k-png** writes PNG sequences up to 7680 × 4320, including upright output. Square output is 5760 × 5760. Choose **8k-prores** for a movie instead. Budget about 7.5 GiB per second at 60 fps for uncompressed 8K frames. Use a proxy for editing. Preview speed depends on the project and hardware.
- **Help → Performance report** shows the actual preview backend, skips and cache use. An interrupted GUI session prompts a recovery reminder on next launch.

## Camera and workspace in 4.0

- Open **Endless**, select the first scene and press **Ctrl+Shift+L**. Under **Motion library**, pick Arc rise, then drag the comparison slider. The left side shows the old settings. Scrub through the move with the bottom slider. Each move returns to its portal at the handoff.
- Truck, crane and dolly position the camera in XYZ. Orbit and orientation use a perspective projection over parallel layers. Handheld adds reproducible angular shake. Auto frame estimates a target from image detail. Target X and Y refer to the source. Target tracking holds that artwork point during travel. This camera works on photographic planes and does not import 3D meshes.
- Aperture approximates depth of field. Focus in and out move the sharp plane between the base and overlays. Use the existing Blur control for shutter angle. Check for exposed edges at extreme angles.
- Create keys in **Ctrl+Shift+D**, then open **Bézier graph**. Select a channel. Drag a node to retime and change its value, or drag its gold handles vertically to adjust incoming and outgoing slopes. Key times stay linked across channels.
- **Journey → Portal destinations** shows the primary aperture in cyan. Add up to eight secondary views. Follow on branch creates a route into a chosen view. Side views include the destination artwork and overlays. Only the primary path continues recursively. In **Route map**, select a node and choose **Connect from current** to splice its remaining journey onto the active prefix.
- Try **Depth-guided portal** for framing based on near objects, with feathering and color matching where reliable. Review the preview before replacing a custom aperture. Use **Estimate photo depth** to paint corrections, inspect the grayscale depth map and save the foreground and reconstructed background in a layered package.
- Drag the Scene browser and Inspector by their title bars. The View menu saves and restores layouts, controls timeline and video lane heights, and edits menu shortcuts. **F11** opens the full-screen preview. Press Space to play and Esc to exit.
- **Queue render** snapshots the current project and encoder selection. Pending renders can be removed before they start. Leave the application open and source files available. The queue is held in memory.

## Camera studio

1. Open **Endless**, select a scene and choose **Journey → Camera studio** (Ctrl+Shift+D). A one-way route needs a following scene.
2. Choose an animated preset to set the midpoint. Drag the gold dot over the source. The dashed frame shows the local crop. The small preview includes the full composition.
3. Click a lane and add a key. Adjust pan, stops or roll. Drag a lane marker horizontally to retime all four channels together. Ramp towards Early to gain speed earlier or Late to delay the push. OK commits one undoable edit.
4. Press Space. The first playback attempts OpenGL automatically. Use **View → OpenGL preview** to change it. Playback speed depends on the driver and artwork.
5. **Journey → Optimize loop** compares nine combinations of last-portal transition and timing at proxy size. It offers a change only for a lower boundary score. Review audio timing and fine detail afterwards.

**Estimate photo depth** saves a new package with a layered route. Open it and compare parallax in Endless camera. Adjust the threshold on the original and retry if edges bleed. Hidden details are approximated. **Neural border expansion** learns color changes from the selected image and extends textures. It can repeat patterns and cannot reliably invent unseen objects.

Select **2160p-mp4** for 4K. Automatic encoding tries NVIDIA NVENC, Intel Quick Sync and AMD AMF, then software. Choose an encoder in Journey or pass `--cpu-encode`, `--nvenc`, `--qsv` or `--amf` to render or batch. Frame rendering and video encoding are separate. Allow space for the intermediate PNG sequence.

## Find your way around the editor

Start a new project with **Ctrl+N**. Drop local PNG, JPEG, WebP or SVG artwork onto the empty canvas, or choose **Open demo**. The gallery shows six example compositions with dimensions and duration. Double-click a thumbnail or use the arrow keys and Enter. Save the project to your own folder.

The left panel shows numbered scene cards with the file type and total artwork layers. Search by name or number. If the selected scene is hidden, the first match becomes active. Check the step number and filename before confirming removal. Use the arrows under **Import artwork** to reorder the selected scene. The trash icon removes its route step after confirmation. Hover over toolbar icons for action names and shortcuts.

The timeline highlights the current segment. Wider segments show artwork and, when space permits, scene names. Narrow segments keep compact timing labels. Zoom the timeline beside **Timeline** to see more detail. The infinity icon beside the transport opens the endless camera.

## Make an endless camera loop

Choose **Open demo → Endless** and press **Space**. Follow the lanterns through the three gates. Open **Journey → Endless camera** (Ctrl+Shift+K), select **Spiral out** and click **Preview loop**. Scrub to inspect a transition. **Apply camera** sets the project to Loop. **Cancel** discards the draft.

- Set one to twelve cycles within the existing duration. Two cycles in twelve seconds take six seconds each. Keep one cycle for a file you plan to repeat in a player. The editor can loop indefinitely. Exports have a finite duration.
- Try **Slow orbit**, **Dolly through**, **Side drift** or **Pure zoom**. Switching motion presets preserves the cycle count, overlay depths and timing checkbox. **Current settings** restores the camera from when you opened the dialog. Choose **Remove holds and timing weights** only when you want to clear scene timing. Holds must fit inside one cycle.
- Pan X and Y move around the route. Zoom pulse adds a gradual push and release. Roll tilts the camera. Leave room near the edges because pan and roll crop the picture to keep it covered.
- Use separate transparent artwork overlays for parallax. Put far and near objects in consistent overlay positions across scenes. Select a position under **Depth**. Zero anchors it to the base, positive values increase relative movement and negative values reverse it. Parallax uses pan or pulse and cannot separate objects in a flat photo.
- Choose **Compare parallax** on a layered project. Drag across the image or use the divider slider. The left side shows the same frame with parallax set to zero. The right side shows your draft. Both sides retain the base pan, zoom and roll. Pause and scrub to inspect the effect. The divider and labels never appear in exports.
- Only overlay positions used on this route appear in the depth selector. The filename identifies the artwork at that position in the current scene. Apply returns to the preview frame. Cancel keeps the previous project and playhead.
- Fit the last portal to the first scene and use **Check loop**. Captions, video and audio retain their original timeline positions, so check those boundaries separately.

## Try the editor

Launch `omegazoom` in the repository root or pass a project directory as the first argument. Choose **Open demo → Journey**, then **Play**. For a recursive project open **InfiniteBook** and select **Check loop**.

1. Select **New**, choose the canvas and use **Import artwork**. The route follows the file dialog order. Move selections up or down as needed.
2. Select a parent in the left list. Drag the cyan box to position the following scene. Drag the lower-right corner to resize, or drag right from outside the box to replace it. The width and height use the same fraction of their respective canvas dimensions. The final scene has no outgoing portal in forward mode.
3. Use **Mid X**, **Mid Y** and **Rotation** to change the midpoint of a camera move. Choose a transition. Feather is in project pixels. Polygon points are normalized inside the portal and must enclose its center. Use `[]` to reset a mask.
4. Set duration and fps. Weight zero assigns time by log magnification. A positive weight replaces that segment's automatic weight. Hold is in seconds at the start of a step. A ping-pong journey spends half its duration on each leg.
5. Press **Space** for playback. Click the segment strip or scrub below it to seek. Press **F** to return to placement. **Branch** duplicates the current sequence with independent placements. Reused artwork shares fit, overlays, exposure and warmth across routes. Double-click a child in **Route connections** to jump to it.
6. Save with **Ctrl+S**. Open the resulting folder's project.json to edit. Use **Package** to embed assets in a new .ozmp file before moving to another PC. Opening a package extracts it alongside the archive into a new .ozm folder.
7. **Ctrl+E** starts a separate worker. Use a fresh output filename for MP4 or WebM or a fresh directory name for PNG. Leave the scratch folder beside the output while exporting. Cancel preserves committed checkpoints. Reselect the same destination to resume a matching job.

Other shortcuts include Ctrl+N, Ctrl+O, Ctrl+I, Ctrl+Shift+S, Ctrl+Z, Ctrl+Shift+Z and Delete. The right inspector scrolls.

## Workspaces and video

Use **F6** for Edit with both panels, **F7** for Arrange with a wider scene browser or **F8** for a large Preview with both side panels hidden. The workspace selector above the canvas switches between them. The ruler shows minutes and seconds.

Open a journey and press **Ctrl+Shift+V** or choose **Video** on the track bar. Choose an upright H.264 MP4 or VP9 WebM up to 128 MiB and 4K. Add up to four silent overlays of up to 30 seconds each. Set its first frame, length in frames and source trim in seconds. Position its center as percentages of the canvas and adjust fit and opacity. You can also drop a video file onto the timeline. Drag the strip to move it or drag its edges to trim it. Moving the left edge also changes the source trim. Hold Shift to snap. Double-click the strip to edit settings. Use Video to change stacking order. Layer 1 sits behind the other clips.

Choose Cut for immediate entry and exit. Fade, Slide, Wipe and Zoom play at both ends of a clip. Set their length in frames up to half the clip duration. The artwork moves behind it. Add audio separately with the WAV controls. Packaging includes the complete source clip, including any original sound and unused footage. Review the source before sharing.

Choose **Blur 90°**, **180°** or **360°** for increasingly long camera exposures. Four samples are combined in linear light. Captions and video layers remain sharp. Use Full or pause on the timeline to inspect motion blur. Proxy playback skips it to favor smooth timing. Portal editing isolates the artwork. Scrub the timeline to see the composite.

Choose **Journey → Render exports with OpenGL** or pass `--gpu` to render or batch. The isolated graphics worker rasterizes the artwork layers and returns full-size frames for checkpointing and software encoding. If the first frame fails the worker switches to CPU rendering. Later errors stop the job. Resume with the same renderer or use a new output path. A software graphics driver may be slower. This option is off by default.

Double-click a video strip and choose **Appearance**. Trim the source edges by percentage, rotate clockwise with positive degrees and choose an Ellipse, Rounded, Diamond or Polygon mask. Cropping recenters the retained pixels without stretching them. Leave at least 5% on each axis. The outline and resize handles follow the rotation.

In **Appearance**, choose a base **Shape**, then use **Add mask** to combine up to four masks on one clip. Each new mask starts as a small diamond-shaped polygon that cuts a hole. Under **Edit mask**, select the mask you want to change. Use **Combine** to choose **Add** to reveal more footage, **Subtract** to cut a hole, or **Intersect** to keep only the overlap.

The editor applies each operation to the result so far. Use **Earlier** or **Later** to reorder the additional masks. Removing the base promotes the next mask. Use **Preview midpoint** to check the result together. The selected mask has its own polygon animation, tracking, inversion and feather keys. Crop, color and rotation affect the entire layer. Saving an appearance preset includes every mask.

Choose **Draw polygon** to trace the first cropped frame before rotation. Click to add points in order, drag to move, right-click to remove or click near an edge to insert. Use 3–64 points without crossing edges. Set **feather** to soften the mask inward by up to half its shorter dimension. With no shape selected, feathering follows the crop rectangle.

For a curved outline, choose **Smooth all** after drawing at least three points. Drag either gold handle to change the tangent and length of the mirrored pair. Ctrl-click an anchor to switch between a smooth join and a sharp corner. **Straight edges** removes all handles. Choose **Unlink handles** to drag the blue incoming and gold outgoing controls independently. Relinking mirrors the outgoing controls.

By default all poses share the same handle settings. Enable **Animate handles at polygon keys** to edit each pose separately. Select or add a polygon key, adjust its handles and check the result at adjacent keys. Turning animation off asks before replacing the keyed handles with the active pose’s settings.

**Mask opacity** adjusts the selected mask’s coverage before combining shapes. At 0%, a subtractive mask stops cutting a hole. Use **Opacity keys** for changes over time. Gold marks show these keys on the timeline. For variable feathering, change **Uniform feather** to **Left to right** or **Top to bottom**. The feather setting and its animation control the starting edge. **End feather** sets the opposite edge of the crop.

Use **Expansion** in Appearance to grow or shrink the selected shape by up to 25% of the shorter cropped dimension. The dashed outline in the polygon editor shows the original contour when expansion is nonzero. Inversion and feathering follow expansion. Check the midpoint preview, especially when shrinking narrow shapes.

For a moving subject, draw a tight polygon around a textured area and choose **Track motion**. The tracker estimates position, rotation and uniform scale. It retries a wider area when the match is poor. Use clips from two frames to 30 seconds. Check the results for drift, especially around occlusion, cuts and sudden movements.

To correct a pose, select its key. Shift-drag to move the whole shape, drag individual vertices, or use **Rotate**, **Shrink** and **Grow**. To resume after losing the subject, select or add a key where the subject is visible, fit the polygon and choose **Track motion** there. Confirm replacement of later keys. Earlier keys and the selected pose stay fixed. Cancelling or failing to find a match leaves the draft intact. Accept the polygon and Appearance dialogs, then save the clip.

Choose **Invert mask** to reveal the cropped picture outside the shape. Set the starting feather, then use **Feather keys** for up to 16 changes. Feather varies linearly and holds its final value. Use **−1** and **+1** to step through frames. The **Key** buttons jump across clip boundaries and motion, polygon (pink) and feather (blue) keys on all video layers.

To animate a polygon, draw the starting shape at 0%, enter a time from 1% to 100% and choose **Add key**. Drag the points over the source frame at that time. Use the selector to revisit the start or any of up to 16 keys. Vertex counts stay fixed until all keys are removed. Each point travels in a straight line between keys. The last shape holds. Check the frames between poses for crossing edges.

Use **Eyedropper** to click a pixel in the cropped, ungraded midpoint. Alternatively enable **Chroma key** and use the swatch to choose a color. Increase tolerance to remove a wider range of colors. Increase softness to smooth the transition. Increase **spill suppression** to reduce residual key-colored fringes. This control affects color without changing transparency. Use **Preview midpoint** to check the composite.

Open **Appearance library** for Golden hour, Silver print, Soft oval and Green screen. **Save current** adds a named copy of the draft to this user’s local library. Select a preset and click **Apply** to bring it into Appearance. Confirm both dialogs to commit it. Removing a local preset leaves existing projects unchanged.

**Save preset** stores the current appearance in a local .ozlook file. Choose **Load preset** on another clip and confirm both dialogs to apply it. Presets include polygon keys, spill suppression, crop, base angle, key, mask, blend and color controls. Footage, clip timing and transform keys stay with the project.

Choose Normal, Multiply, Screen, Overlay, Darken, Lighten or Difference to blend with the layers underneath. Adjust exposure in stops, warmth, contrast, saturation and gamma. **Preview midpoint** shows the current draft in the composition. Click it again after adjustments. **Reset** restores the appearance defaults. Choose **OK** and then **Save** to commit, or cancel to discard. Color settings apply to the entire clip. The original file stays unchanged.

Double-click a clip and choose **Edit motion**. Enter **Spin °** as the signed offset from the base angle at each key. A key at 100% with 360° spins once clockwise from the starting pose. Use −720° for two counterclockwise turns. Use Linear for constant speed. Each key accepts up to four turns either way. The layer’s center, fit and opacity set its starting pose. Choose **Add key** and enter a time from 1 to 100% of the clip. Set the new center, fit and opacity, then confirm with **OK** and **Save**. Keys sort by time. Choose the incoming curve on each row. Smooth eases both ends, Linear keeps constant speed, Ease in accelerates, Ease out slows down and Hold jumps on arrival. The last pose holds. Moving or trimming the clip retains the relative timing. Click a green diamond to select its pose. Drag it along the lane to retime it between its neighbours.

Click the middle of a video strip to select that clip at the playhead. If the playhead is outside the clip it moves to the midpoint. Drag inside the mint outline to move the video or drag any corner to resize it about its center. Release to apply. The outline shows the pose before transition effects. Esc clears the selection. Static clips change throughout. For animated clips, moving or resizing updates the nearest whole percentage of the clip, adding a key if needed. At 0% it edits the starting pose. Use Undo to reverse an edit.

Strips wider than 85 pixels show a thumbnail of the first frame after source trim. Zoom the timeline to see short clips.

Choose **2×** through **16×** beside Timeline for finer editing. Scroll horizontally to pan or choose **Fit** to see everything. The slider still covers the whole project. For any transition except Cut, drag either gold tab at the top of the strip to adjust both ends together. Undo restores the previous duration.

Press **Ctrl+Shift+O** to browse thumbnails of up to 12 recent projects. Clear history removes the local list and leaves projects on disk.

A single Cut clip or blur requires version 2.1 or later. Stacked clips and transition effects require 2.2. Video keyframes require 2.3. Curves other than Smooth require 2.4. Non-default video appearance settings require 2.5. Spin, polygon masks, feather and chroma key require 2.6. Animated mask keys and spill suppression require 2.7. Saving over an older project creates a versioned manifest backup. Restart incomplete exports from previous versions.

## Scene color

Select a scene and scroll to **Artwork**. Try **Contrast** at 1.10 for stronger separation, **Gamma** at 1.15 to lift midtones, or **Saturation** at 0 for monochrome. All three default to 1. **Reset color** also resets exposure and warmth. Undo restores the previous settings. Grades apply to the artwork and its overlays everywhere the scene is shared. Captions stay independent.

Non-default contrast, gamma or saturation requires version 1.9 or later. The first upgrade saves the previous manifest in a versioned backup. Finish or restart exports from earlier versions before switching releases.

## Motion, captions and templates

- Select a scene with a following scene and press **Ctrl+K**. Choose **Soft push**, **Drifting dissolve**, **Spiral entry** or **Snap zoom** and click **Load preset**. This replaces the move's keys, midpoint motion and blend. **Original move** restores the settings from when the dialog opened.
- Select a curve and drag a dot horizontally to change its timing or vertically to change pan, zoom or angle. You can also type exact values. Select **Preview selected key** to see the nearest rendered frame with the current draft. **Save** commits the move as one undoable change.
- Press **Ctrl+T** for captions. Choose **Static**, **Fade**, **Rise**, **Pop** or **Reveal** for each row. Animated captions require 1.8 or later. A project upgraded to schema 4 retains the previous manifest in a versioned backup.
- Choose **Journey → Save route template** to create an .ozt file. It contains the active route's placements, masks, keyframes, transitions, timing, canvas settings and caption text. Review the text before sharing. The template omits media, file paths, scene-specific grading and edge-correction gains.
- To reuse it, order the same number of scenes and choose **Journey → Apply route template**. The new route uses your artwork in order. Canvas, timing, direction and captions change across the project. Narration stays attached. Use Ctrl+Z to restore the previous project settings.

Try the **Window** demo with **examples/Harbor.ozt** in the installation directory. The template has two slots, four animated captions and a spiral move.

## Create a journey automatically

1. Import artwork in journey order or open **Canal**. Choose **Journey → Automatic journey** (Ctrl+Shift+J). The editor searches for reliable nested crops and adds a feathered blend where it finds one. Otherwise it centers a dissolve on a region with strong local detail. Existing masks, perspective corners, color corrections and keyed moves protect their transitions.
2. Review the first frame and the counts of aligned, focused and retained moves. Choose **Add route** to keep the result alongside the original. Duration, direction and scene order stay the same. Loop mode includes the closing transition.
3. To add an outer scene, select the scene you want to enter and choose **Journey → Expand artwork**. Review the expanded frame and save it to a new PNG. The new route zooms from that image into the original scene. Keep the PNG with your project or package the project before moving it. Undo removes the route and keeps the PNG on disk.

Expansion uses the selected scene's artwork, overlays and color grade at project resolution. It fits the artwork into the center 75% of each dimension and synthesizes the margins from local gradients and example patches. This offline technique works best for backgrounds and textures. It can repeat objects or break straight lines. Inspect the preview before saving.

## Batch export

Choose **Journey → Batch export** (Ctrl+Shift+E), check the desired profiles and optionally select all routes. Choose a parent directory. The editor creates a new timestamped folder and processes one output at a time. The progress display identifies the current job. Use the existing pause and cancel controls during rendering. The batch stops at the first failure or cancellation. Completed files stay in place. The batch.json report lists each route, profile, output and status. Resume an interrupted render individually using the same route, profile and output path.

## Preview performance

Press **Space** to play. The composition header shows displayed frames per second, skipped frames and cache hits for this playback. **Auto** adjusts resolution against the project frame rate. Use a fixed proxy for a stable preview size or **Full** to inspect the project pixels. During playback the worker prepares up to two upcoming frames when it has time. Returning to a recent frame can reuse a cached image.

For large upright JPEGs up to 32 MP, reduced previews can load a smaller image directly from the JPEG decoder. Choose **Full** to check fine detail. Export uses the original artwork.

Choose **View → OpenGL preview** to draw the composition, scale the image, composite animated captions and display editing guides through OpenGL. Qt uses the available graphics driver, which can be software on remote desktops. If context creation fails the editor continues on CPU. Leave this session-only option off if your driver is unreliable. The isolated worker also rasterizes artwork and overlays into OpenGL framebuffers. Scene traversal, grading, transitions and video encoding use the CPU. Export rendering has a separate OpenGL option. Readback can make OpenGL slower on some systems. If you see artifacts or slower playback, turn it off.

**View → Clear preview frames** drops the timeline cache. This cache holds up to 96 MiB of image data in addition to decoded assets. Project edits and quality changes invalidate it. Source checks use file size and modification time. Restart the editor if you replaced artwork while preserving both.

## Align a portal

1. Choose **Open demo → Canal** and select the first scene. The starting box is deliberately offset. Click **Align…** or press **Ctrl+Shift+A**.
2. Review the proposed position in **Overlay**. Move the opacity slider, or choose **Difference**. Matching pixels appear dark. For Canal, the correct settings are 30% left, 20% top and 40% scale.
3. Adjust the percentages if needed. Choose **Suggest feather** for a soft edge, or keep your existing transition. **Test blend at midpoint** renders the selected pair with its mask and camera motion. It omits captions and deeper scenes.
4. Choose **Apply portal** to commit the placement and blend together. **Ctrl+Z** restores the previous settings. Cancel leaves the project unchanged. Play the entire journey to check both ends of the move.

The matcher searches for the next scene as an upright crop approximately 8–95% of the current canvas. It uses the current fit, overlays and color adjustments. Choose manual placement when the images have little in common, repeat the same pattern, or require rotation or perspective. Correlation measures visual similarity. It cannot establish that the location is the one you intended.

## Fit a tilted opening

1. Choose **Open demo → Window** and select the first scene. Press **Ctrl+Shift+P** or choose **Perspective and edge colors** in the inspector.
2. Leave the child pins at its corners and drag the parent pins to outline the opening. To align shared landmarks instead, drag each numbered pair onto the same detail in both views. Keep the points clockwise, starting at the upper left. The full child must fit inside the parent.
3. Toggle **Match edge colors** on to estimate a correction. Adjust its strength, choose a time and click **Preview** to check the isolated pair. For an existing correction, toggle off and on to recalculate after artwork changes. If the border has inconsistent colors, leave matching off and use a feathered blend.
4. **OK** applies the change in one undo step. **Restore** reloads the settings from when the dialog opened. **Use rectangle** clears corners and color correction and returns to the previous rectangular placement. Use this to resume editing the cyan rectangle or automatic crop matching.

The editor supports moderate, upright perspective. It stores the solved corners and applied RGB gains. Reopening starts with pins at the solved corners. Source images stay intact. Projects using these features require version 1.4 or later. The first upgrade from schema 2 saves a copy of the earlier manifest in `project.json.v2.bak`.

## Find matching points and inspect a seam

Open **Canal**, select its first scene and press **Ctrl+Shift+P**. The editor compares the two isolated scenes locally. Choose **Show points** to see the matching details, then **Fit matched points** to try the suggested corners. Check the preview and click **OK** to apply. **Restore** returns to the original placement. The points and fit error describe the initial automatic suggestion, even after manual changes.

The search starts with an existing four-corner placement or a detected rectangular crop. If crop detection fails, the current rectangle guides the search. For a tilted surface, set approximate corners, click **OK** and reopen the dialog to refine them. Strong tilt, repeated patterns, little shared detail and substantial rotations can prevent a useful match. Manual placement stays available.

Enable **Edge map** to compare the parent and child along the inside of the aperture. Teal marks a mean absolute RGB difference below 12, amber marks 12 to under 32, and red marks 32 or more on a 0–255 scale. The numbers compare the uncorrected edge to the current color correction. They describe source differences before feathering, movement and deeper layers. Inspect the actual transition with **Preview**.

## Edit timing and masks

Drag the middle of a purple caption bar to move it without changing its duration. Drag either end to trim it to a whole frame. Hold **Shift** to snap within ten screen pixels of the playhead or a scene boundary. A move snaps its first frame. Undo reverses one drag. For short or overlapping bars use **Ctrl+T** for precise entry.

Select a scene that leads to another scene. Choose **Shape / smooth mask** in the portal inspector to create an ellipse, a rounded rectangle or a hexagon. Smooth current polygon cuts the corners of a 3–32 point mask and doubles its point count. Drag the resulting vertices or use **Mask coordinates** to fine-tune them. Save a route template to reuse the result.

## Preview and mix two WAV tracks

1. Move to the frame where the voice should start. Press **Ctrl+M**, choose a local PCM WAV, then select **Start at playhead**. Trim removes time from the source. The timeline start adds silence before it. Gain and fades affect both playback and export.
2. Save the track. A blue marker shows its start. The waveform shows the louder channel after trim, gain and fades. Red peaks above 0 dBFS indicate possible clipping. Lower **Gain** in Narration to correct it.
3. Press **Space** to start or pause. Click or drag the waveform to seek, then press Space again. **Mute preview** and the volume slider affect only this listening session. The editor follows the output clock during playback. Loop and ping-pong repeat the project soundtrack from the beginning of each cycle.

4. With the first track attached, choose **Track 2** (Ctrl+Shift+M). Set the second WAV’s trim, timeline start, fade and gain independently. The orange marker shows its start. With two tracks the waveform adds peak magnitudes as a conservative warning. Reduce gain if the mix sounds distorted. Clearing the first track promotes the second to the first slot.

Two tracks require version 2 or newer. Save a backup before sharing with earlier versions. Portable packages include both WAVs. MP4 and WebM export one stereo mix at 48 kHz. Two-track export uses a temporary 16-bit PCM file of about 11 MiB per minute beside the video job.

The editor uses the default audio output. If it is unavailable, preview continues visually. Source WAVs may contain mono or stereo PCM at 8–192 kHz, up to 128 MiB. Preview resamples to 48 kHz with linear interpolation. The two-track export uses the same mixer. Single-track export uses FFmpeg resampling, so the signals can differ slightly.

## Export an MP4

Open **Export** (Ctrl+E) and select **1080p-mp4** or **720p-mp4**. Choose a new filename. MP4 uses H.264 with 8-bit 4:2:0 color and places playback metadata at the front of the file. The movie is silent unless you attach narration. Captions are rendered into the picture. The folder beside the destination holds temporary frames until verification completes. Windows includes all required codecs. Linux development builds need FFmpeg with libopenh264 or libx264 and the AAC encoder for narration.

## V1 editing and review

- Press F1 for help. Import a folder or a selection. Preview resolution adapts during playback. Ctrl+Left and Ctrl+Right step through frames.
- Ctrl+K opens camera keyframes. Add offsets along a move and adjust pan, zoom stops and angle. In placement mode drag gold mask vertices, double-click to insert and right-click to remove. Focus the canvas and use arrows to nudge a portal.
- Ctrl+G opens the route map. Ctrl+R checks source files and framing. Use the View menu for guides and high contrast.
- Ctrl+T adds captions. Review font coverage on the export PC because glyphs depend on installed fonts. Ctrl+M and Ctrl+Shift+M attach up to two local mono or stereo PCM WAVs with timing, gain and fade controls. Press Space to monitor the track with the animation. MP4 uses AAC audio. WebM uses Opus. Both encode at 48 kHz.
- Pause or cancel while producing frames. CLI users can pass `--control path.txt` and write `pause`, `run` or `cancel` to that file. Final encoding may take additional time.

## Build on Windows x64

Use a Visual Studio 2022 x64 Developer PowerShell with the C++ workload, Qt 6.8.2 MSVC x64, Git, CMake 3.22+ and Ninja. Set CMAKE_PREFIX_PATH to the Qt installation and VCPKG_ROOT to a bootstrapped vcpkg checkout. The CI workflow shows the pinned checkout. Qt is installed separately from the manifest dependencies.

```powershell
cmake --preset windows
cmake --build --preset windows
ctest --preset windows
build/windows/omegazoom.exe examples/Journey.ozm
```

Ensure the Qt bin directory is on PATH for development tests. The MSVC CI artifact is for source compatibility and excludes the encoder. For the complete offline MSI, use the [Windows packaging guide](packaging/windows/README.md). The cross-build ships a dedicated FFmpeg configuration with its own OpenH264, AAC, VP9 and Opus encoders and probe.

## Build on Linux

Install a C++20 compiler, CMake, Ninja, Qt 6.5+ base, OpenGL Widgets and SVG development packages, libarchive with ZIP support, libwebp, and FFmpeg with ffprobe on PATH. On Debian 13 the development packages include qt6-base-dev, libqt6opengl6-dev, libgl-dev, qt6-svg-dev, libarchive-dev and libwebp-dev.

```sh
cmake --preset release
cmake --build --preset release
ctest --preset release
build/release/omegazoom examples/Journey.ozm
```

## Headless operations

```sh
omegazoom align --project examples/Canal.ozm --step 1
omegazoom template --project examples/Window.ozm --out Window.ozt
omegazoom apply-template --project examples/Window.ozm --template examples/Harbor.ozt --out Harbor.ozmp
omegazoom journey --project examples/Canal.ozm --out Automatic.ozmp
omegazoom expand --project examples/Window.ozm --step 2 --out Expanded.ozmp
omegazoom batch --project examples/Five.ozm --presets 720p-mp4,1080p-webm --all-routes --out deliveries
omegazoom inspect --project examples/Journey.ozm --json
omegazoom validate --project examples/InfiniteBook.ozm
omegazoom render --project examples/Journey.ozm --preset 1080p-mp4 --out journey.mp4
omegazoom render --project examples/Journey.ozm --route main --preset 1080p-webm --out journey.webm
omegazoom render --project examples/Five.ozm --preset 720p-webm --out small.webm
omegazoom render --project examples/Five.ozm --preset png-sequence --out frames --resume
omegazoom package --project examples/InfiniteBook.ozm --out book.ozmp
omegazoom unpack --project book.ozmp --out restored.ozm
```

The read-only align command uses a one-based step and the active route unless --route is supplied. The last step has a child only in Loop mode. A completed comparison returns zero even when accepted is false. Check accepted before using normalized x, y and scale.

The CLI emits JSON lines on stdout and errors on stderr. Exit codes are 0 success, 2 project/arguments, 3 asset, 4 preset, 5 cooperative cancellation, 6 storage/package, 7 rendering/encoding. A forced process kill returns the OS termination status.

## Projects and recovery

Omega keeps the project in project.json, including relative references to the artwork. Save As writes an editable folder. Use a portable package to move the original media. Saving over a project keeps project.json.bak and a separate backup when the schema changes.

The editor checks for unsaved edits every 20 seconds. In 6.0.1, automatic snapshots and pre-save versions share a rolling limit of 30 Omega files. Repeated unchanged snapshots can reuse the last file. Legacy timestamped files stay readable outside the rolling limit. Project history lists both kinds of version. Recover latest snapshot opens an autosave as a copy. Before the first save, snapshots live under the application’s local data folder. Preserve both project.json and its backup before any manual recovery.

A job stores a snapshot, hashes and a checksum per committed PNG. A checkpoint commits every 60 frames and at the end. A video becomes visible at the destination after FFprobe checks and first/last seek tests. If settings, sources or the renderer change, start a new destination. Keep backups and use trusted local projects. Preview frames and thumbnails use separate worker processes. These processes have the same file permissions as the editor.

## Limits of this build

- 32 million pixels per raster, extended to 256 million for normal-orientation JPEGs with regional decoding. WebP files and portable assets have a 128 MiB limit. SVG uses a constrained 2 MiB subset with shapes, groups, paths and gradients. Convert text to paths. Scripts, embedded images, stylesheets and external references are rejected.
- Canvas presets are 1920×1080, 1080×1920 and 1080 square. MP4 profiles fit the long edge to 3840, 1920 or 1280. WebM profiles fit the long edge to 3840, 1920 or 1280 with even dimensions. PNG sequences use project pixels. Frame rates are 24, 25 or 30 fps. The 2160p-webm preset needs considerable disk space for intermediate PNGs.
- A route has up to 4096 steps. Each frame rebases to the current scene and renders visible children until the footprint becomes subpixel or a repeated cycle stops shrinking. An illustrated loop works best with nested portals well below full size. Large rotation can reveal the backdrop. Review the rendered transition visually.
- This is a developer build. Installation, commercial redistribution, accessibility and low-memory targets still require qualification.
