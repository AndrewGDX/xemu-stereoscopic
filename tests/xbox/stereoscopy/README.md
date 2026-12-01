# Vulkan stereoscopy

Stereo is supported on Intel macOS with Vulkan 1.2, two viewports and vertex
viewport-index output. Half SBS is the prototype default. Other backends and
platforms remain mono. Open the overlay with Ctrl+Shift+F1 (Fn may be necessary
on a Mac keyboard) or the first player's mapped L1+L2+L3 chord.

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
