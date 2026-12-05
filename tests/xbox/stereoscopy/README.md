# Vulkan stereoscopy

Stereo is enabled on macOS (Intel and Apple Silicon), Windows and Linux when
the Vulkan GPU supports Vulkan 1.2, multiViewport, vertex viewport-index output,
at least two viewports and at least 256 bytes of push constants. Half SBS is
the prototype default. Other rendering backends and unsupported GPUs remain
mono. Windows, Linux and Apple Silicon stereo rendering still need runtime
validation; the capability checks alone do not establish driver compatibility. Open the overlay with Ctrl+Shift+F1 (Fn may be necessary
on a Mac keyboard) or the first player's mapped L1+L2+L3 chord.

The Stereoscopic Overlay menu action and both shortcuts always open the
overlay, including with OpenGL or an unsupported Vulkan GPU. Video settings
remain usable in mono. The overlay shows each unmet stereo requirement and
its reported limit; scroll to reach settings below a long error message.
The log records the GPU/driver, stereo capability checks, rendering and
overlay transitions, and failed image allocations (Vulkan result, image
dimensions/format, memory heap budgets and mono retry result). Initialization
errors are logged and retained in the overlay. A failed image allocation
disables stereo until the renderer is restarted; it does not close the overlay.

On devices using geometry shaders (normally Windows and Linux), every emitted
vertex forwards its eye, displacement and viewport index. Validate this path
with the geometry XBE below in mono and stereo: both eyes must contain the
scene, with the expected disparity, and Vulkan validation must report no
missing shader inputs or viewport errors. Compare stereo Off against the same
XBE on original Xbox hardware.

The two instances use separate viewports and scissor rectangles in a wide
color/depth target. Layered framebuffers were tested on Radeon Pro Vega 20:
they corrupted the scene even with one unshifted instance; a single-layer
framebuffer did not. The viewport approach preserves instancing and avoids
that failure. Surface uploads, render-to-texture copies and blits preserve
both images. Guest downloads and occlusion reports use the logical left eye;
query batches replay the right eye after the query ends.

Separation and convergence use the formula in the proposal. The per-eye NDC
offset is clamped to ±0.2 after dominant-eye scaling; there is no maximum-depth
cap. UI zero is neutral. UI detection uses generic state/position signals;
unrecognized backgrounds use the primary UI layer. A screen-space copy of a
stereo scene retains its existing disparity. No title checks are used.

Full SBS fits a 32:9 pair into the existing window. Half SBS encodes the pair
into 16:9. Selected 4:3 content is centered inside each 16:9 eye canvas.
MetalFX and frame interpolation are bypassed during stereo. The Shader tab
contains all effects from the supplied StereoAdjust.fx. The overlay is drawn
after those effects and stays at zero disparity. Configuration is saved on
close, while edits apply live.

Dynamic cubemaps preserve both eyes through face-to-texture copies when all
six single-level faces have compatible stereo render targets and the device
supports cube arrays. Static cubemaps and unsupported layouts retain the
ordinary upload path.

`Mono Reflections` in Video & Stereo uses the left reflection image for both
eyes. It is off by default, so stereo cubemap reflections remain enabled.
Changes apply live and are saved when the overlay closes.

`Correct Projected Texture Depth` is enabled by default. Screen-projected
lighting and reflections must sample their source eye at the displaced
fragment position; retaining the original UV applies disparity twice. The
correction recognizes UVs matching the original screen position within one
source texel, with matching screen-space gradients. It only affects stereo
render-target textures on perspective geometry. This is a generic compatibility heuristic, with no title checks;
disable it if another game intentionally uses a similar projection.

## Bloom copies and auxiliary shadow targets

Full-screen copies of a stereo scene preserve the source image's disparity,
including when pretransformed vertices retain a constant W other than 1.
Halo 2 uses W = 16384 for its bloom rectangles. Shifting these rectangles
again displaced the glow and exposed a strip at the image edge. Recognition
requires a direct position passthrough shader, a constant positive W and Z,
and immediate vertices covering the target in guest screen coordinates.
Oversized rectangles clipped to smaller destinations are included.
Transformed geometry is excluded. This correction is automatic and does not
depend on Normalize Projection Depth or UI Detection.

`Mono Auxiliary Render Targets` is enabled by default in Video & Stereo
(`display.stereoscopy.mono_auxiliary_targets = true`). It suppresses camera
displacement for smaller targets with both depth testing and depth writes
disabled, provided the target neither contains nor samples a stereo scene.
This keeps light-space shadow masks and their blur passes independent of
the viewing eye. The receiving scene geometry still renders in stereo.
The reference dimensions come from the latest depth-tested, depth-writing
scene draw and are reset on surface flush, including state loads.

This is a generic compatibility heuristic, without title IDs, shader hashes,
fixed target sizes or game-specific constants. The guest does not identify
the purpose of an offscreen draw, so it cannot be guaranteed for every game.
Disable the checkbox if a game intentionally renders a smaller camera view
without depth testing. Same-sized targets, depth-tested targets and copies
of existing stereo scenes retain their usual stereo behavior.

For regression, load Halo 2's `vm-20261203145637` (sun/glow) and
`vm-20261203161557` (projected shadows) on cloned disks. Disable async pipeline
compilation and vignette X/Y, advance the same 30 frames for each comparison,
and capture both eyes. Bloom must remain aligned with its source eye; the
shadow under the fallen character must stay on the floor without the bright
edge strip. Toggle Mono Auxiliary Render Targets to reproduce the shadow
error. Repeat with zero separation, dominant/swapped eyes, UI Detection Off
and Safe, Normalize Projection Depth off/on, and fractional/integer scales.
Zero separation must match the old build and produce identical eyes.

For a hardware fixture, extend the nxdk/pbkit XBE below to render a silhouette
into a smaller color target with depth testing/writes disabled, blur it, and
project it onto a sloping floor. Separately copy and blur the scene with
passthrough rectangles at W = 1 and W = 16384, using identical screen XYZ.
Compare stereo Off against original Xbox hardware. In stereo, both W variants
must preserve the source disparity and both eyes must project the same
light-space mask. Include transformed quads, a smaller depth-tested camera
view, a same-sized target and a stereo-scene downsample as negative controls.
This is a suggested parity fixture; no hardware execution is claimed.

## Depth-tested projected shadows

`Correct Shadow Map Depth` is enabled by default in Video & Stereo
(`display.stereoscopy.shadow_map_depth = true`). Mortal Kombat: Deadly
Alliance renders orthographic silhouettes and their blur passes with depth
testing and writes enabled. Those passes previously acquired camera disparity
and were tagged as stereo scenes. Projecting their textures onto the floor
then gave the shadows incorrect depth; screen-space UV correction cannot
repair light-space projection.

The option recognizes untextured orthographic targets smaller than the
current guest video mode in both dimensions. It keeps their eye displacement
at zero and propagates that classification through render-target texture
copies and filtering into other smaller targets, including depth-tested
passes. The receiving floor geometry retains its normal stereo projection.
Perspective views, full-sized targets and copies of stereo scenes are
excluded. The reference size accounts for interlacing and guest antialiasing,
independently of the host resolution scale. Toggling the option flushes surface
provenance so it also applies to already-cached maps.

This is a compatibility heuristic without title IDs, shader hashes, fixed
map sizes or game-specific constants. The guest does not distinguish a
shadow silhouette from every other untextured orthographic offscreen view;
disable it if another game intentionally needs stereo in such a view.
Perspective shadow maps and unrecognized projection shaders are outside
this heuristic. `Correct Projected Texture Depth` and `Mono Auxiliary Render
Targets` retain their separate behavior.

For regression, load Deadly Alliance's `vm-20261203161557` on cloned disks,
disable async pipeline compilation and vignette X/Y, advance 30 frames and
compare both eyes with the option off/on. Shadows must stay attached to the
floor and the fighters' feet. Repeat at zero separation, different convergence
values, dominant/swapped eyes, UI Detection Off/Safe/Unsafe, fractional and
integer scales, and after live toggles/state loads. At zero separation the
option must not change the image.

For hardware parity, extend the nxdk/pbkit XBE below with an untextured
orthographic silhouette rendered into a smaller color target with depth
testing and writes enabled. Blur it through two smaller targets with depth
comparison ALWAYS and writes enabled, then project onto a sloping floor.
Stereo Off must match original Xbox hardware. In stereo the silhouette and
blur images must be identical between eyes while the floor and projected
shadow acquire matching disparity. Include a smaller perspective camera
view, a full-sized orthographic view, and a scene downsample as negative
controls. This is a suggested hardware fixture; no hardware run is claimed.

## Scaled projection depth

`Normalize Projection Depth` is disabled by default in Video & Stereo. Enable
it for games with ineffective convergence, such as Halo 2. Some
games multiply their homogeneous projection by a common scale. The image and
depth buffer are unchanged by that scale, but using raw clip W as stereo
distance makes the convergence range ineffective. In the supplied Halo 2
cutscene state, the spatial part of the projection's W row has length 16384.
The old maximum Convergence of 1000 (100 internally) therefore corresponds to
only 0.0061 scene units. Raising the slider limit alone would require a
different range for each game's projection.

The correction recognizes a final direct DP4/DPH write to position W using
a constant projection row, including writes through R12. It multiplies
stereo convergence by the length of that row's XYZ coefficients, which is
equivalent to dividing stereo distance by that scale. Guest position W,
depth, texture coordinates and perspective interpolation remain unchanged.
Fixed-function shaders and unrecognized programs retain the original path.
Relative constants, nonidentity XYZ swizzles and later unsupported W writes
are deliberately excluded. There are no title checks or fixed scale values.

This is a compatibility heuristic: a general vertex program can calculate
W arbitrarily, and a combined model/projection row can include model scale.
It cannot recover consistent world units from every shader. Disable the
checkbox if it changes another game's intended depth. With it disabled,
the original convergence formula is used. Convergence 0 and Separation 0
are unaffected by normalization; UI detection/depth retain their settings.

For runtime regression, load Halo 2's `vm-20261203145637` on a cloned disk,
enable Normalize Projection Depth, advance 30 frames with synchronous
pipeline compilation and capture at
Convergence 0, 12 and 100. Disable vignette X/Y for comparisons. Different
scene surfaces should acquire different disparity with increasing
convergence; subtitles should retain their UI disparity. The disabled
capture must match the old build, and zero separation must match with the
option on and off. Repeat with dominant and swapped eyes, fractional scales,
and live checkbox changes. The supplied state is a cutscene; also check
gameplay, menus and weapon rendering before claiming full title coverage.

For hardware parity, use an nxdk/pbkit XBE with a perspective DP4/DPH shader
and near/far colored geometry. Render the same scene with all four projection
rows scaled by 1 and 16384 before the shader's perspective divide, preserving
the same viewport transform. Both must match on hardware and with stereo Off.
With normalization on they must also have matching disparity in xemu. Include
an orthographic row with zero XYZ, a later MOV to W and a relative-constant
variant to verify the fallback. The existing `xbe/` fixture covers the
unrecognized MOV-to-W path; this scaled-projection case is an additional
suggested hardware fixture, not a recorded hardware result.

## Depth-based post-processing

Depth render targets are copied and packed as one wide eye pair. Separate
right-eye depth transfers with a nonzero X offset produced corrupt depth
samples on MoltenVK, causing fog outlines in Call of Duty 2: Big Red One and
unequal blur/DOF in Need for Speed: Carbon. This correction applies to every
stereo depth texture; it needs no compatibility setting. Guest readbacks
continue to use the left eye. Each eye is scaled before joining the pair,
including at fractional resolution scales.

For regression testing, load a scene with depth-based fog or DOF, set
separation to zero, advance an identical number of frames, and run
`check-captures.py --zero capture.png`. Repeat at 0.75x, 1x and 2x, then
restore separation and check that fog/DOF follows each eye's geometry.
The original CoD scene fails this check before the fix and passes afterward.
For hardware parity, use a pbkit XBE that renders overlapping near/far
geometry to a Z24S8 target, samples its depth in a full-screen fog pass, and
shows the packed depth/stencil channels. Compare stereo Off against original
Xbox hardware; zero separation must reproduce that result in both eyes.
Also exercise Z16, partial depth/stencil clears, and state reloads.

## Downsampling

`Downsampling`, immediately below `Resolution Scale`, reduces the finished
Vulkan game image to the current guest mode's 1x resolution. Choose `Box
(SSAA)` to average all samples, `Nearest` to select the central source sample,
or `Bilinear` to interpolate around the source center. Box is recommended for
antialiasing; Nearest does not average samples. At 2x, Box averages 2x2 source
pixels; at 3x and 4x it averages 3x3 and 4x4, respectively.

The default is Off, which preserves scaled output. At 1x or below the option
has no effect, and its selection is retained. The separate OpenGL renderer
does not implement downsampling. The Vulkan path supports both Metal and
OpenGL presentation, mono and both SBS modes. Stereo eyes are filtered
independently. Game video overlays and stereo effects are reduced with the
scene; emulator menus and the settings overlay are drawn afterward.

The existing `Filter` is applied **after** downsampling. For example, 2x
rendering of a 640x480 mode is reduced from 1280x960 to 640x480, then FSR (when
selected) upscales that 640x480 image to the window. Nearest window filtering
keeps a crisp native pixel grid. Active downsampling bypasses MetalFX and
frame interpolation without changing their saved settings. Screenshots and
save-state thumbnails consume the reduced game texture.

The setting applies live and is saved on overlay close as
`display.quality.downsampling = "off" | "box" | "nearest" | "bilinear"`.

## Automated checks

```sh
ninja -C build tests/xbox/stereoscopy/test-stereoscopy \
  tests/xbox/stereoscopy/test-stereo-overlay
build/pyvenv/bin/meson test -C build --no-rebuild \
  test-stereoscopy test-stereo-overlay --print-errorlogs
```

These cover settings normalization, invalid values, coherent cross-thread
snapshots, paired overlay geometry for Half/Full SBS, input capture and saving
only on close. The overlay test uses SDL's dummy driver and real ImGui draw
data, without game assets or a GPU.

Downsampling settings normalization and configuration round trips are covered
by those tests. An optional GPU test exercises the production sampling kernel
against independent CPU expectations for checkerboards, diagonals, solid eye
regions and varying colors at 2x/3x/4x in mono and SBS:

```sh
ninja -C build tests/xbox/stereoscopy/test-downsampling
XEMU_TEST_GPU=1 build/pyvenv/bin/meson test -C build --no-rebuild \
  test-downsampling --print-errorlogs
```

This test translates only the shader interface to OpenGL 4.1 so it can run
without game assets; it does not validate Vulkan resource synchronization.
For integration, capture the same guest frame with Off and each downsampling
method at 2x/3x/4x. Off must retain scaled dimensions; enabled methods must
produce 1x dimensions per eye. Repeat at 1x and fractional scales, where all
methods must match Off. Exercise live filter/scale/SBS changes, static frames,
PVIDEO movies, screenshots, state loading, and MetalFX/interpolation restoration.
For FSR, enlarge the window and verify it consumes the reduced texture on both
presentation backends. Run the existing XBE fixture on hardware and xemu at
1x/Off for hardware parity; downsampling itself is a presentation enhancement.

Use the existing `scripts/bench-det.py` with a cloned Most Wanted state for
rendering checks. Set `XEMU_TEST_CONFIG` to the source config. Use the same
frame schedule for every arm. Disable vignette X/Y for pixel comparisons.
`check-captures.py` checks zero separation, the dominant left reference eye,
output eye swapping and Full SBS pillar bars from actual PNG captures:

```sh
python3 tests/xbox/stereoscopy/check-captures.py \
  --zero zero.png --dominant-left dominant-left.png \
  --normal normal.png --swapped swapped.png --full-4x3 full-4x3.png
```

The Mac fork normally loads MoltenVK directly, bypassing Vulkan validation
layers. For validation, use `XEMU_VK_DRIVER=/usr/local/lib/libvulkan.1.dylib`
and `VK_DRIVER_FILES=/usr/local/share/vulkan/icd.d/MoltenVK_icd.json` with
`display.vulkan.validation_layers=true`. Compare findings against a mono
reference: the existing driver path reports portability feature and scratch
buffer synchronization diagnostics independently of stereo.

Stereo Metal screenshots on Intel use managed textures and synchronize GPU
writes before CPU readback. Shared textures are unavailable on non-Apple
GPU families; see [Apple's storage-mode documentation](https://developer.apple.com/documentation/metal/mtlstoragemode/shared).

## Hardware fixture

`xbe/` is an nxdk/pbkit geometry fixture. Build it with an installed
[XboxDev/nxdk](https://github.com/XboxDev/nxdk) toolchain:

```sh
make -C tests/xbox/stereoscopy/xbe NXDK_DIR=/path/to/nxdk
```

Run the resulting XBE on original Xbox hardware and in xemu with stereo Off.
The four colored rectangles must agree. In xemu select 16:9, UI detection Off,
Separation 20, Convergence 20 and disable the Shader effects. Red is on the
convergence plane, green/blue have far disparity, and yellow reaches the
per-eye 0.2 NDC clamp. Repeat with each dominant eye and extreme convergence.
For an automated measurement from captures:

```sh
python3 tests/xbox/stereoscopy/check-captures.py \
  --geometry-mono fixture-mono.png --geometry-stereo fixture-sbs.png
```

The fixture source is provided; building it requires nxdk, and hardware
execution must be performed separately. For additional fixed-function,
depth/stencil, report and surface-copy parity cases, use
[nxdk_pgraph_tests](https://github.com/abaire/nxdk_pgraph_tests) on both hardware
and xemu. Exercise CPU uploads/downloads, render-target textures, partial
clears, small query pools, fractional resolution scales, state loading and
repeated Off/Half/Full changes before upstream submission.

For cubemap parity, use an nxdk/pbkit XBE rendering six differently colored
faces with near/far markers, then sample the cube on a reflective mesh.
Compare mono against original hardware and check marker disparity in stereo,
including fractional scales and swapped/dominant eyes.

For projected-light parity, render a light footprint to a smaller target and
project it onto a sloping floor using screen XY multiplied by clip W. Compare
mono against original hardware; in stereo, check that the projection follows
the source eye once, including fractional render scales and swapped/dominant
eyes. Also include a world-space projector whose UVs differ from screen XY:
the compatibility option must leave that projection unchanged.
