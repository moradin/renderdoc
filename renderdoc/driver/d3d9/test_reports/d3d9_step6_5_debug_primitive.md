# Step 6.5: debugging a fragment's primitive, and the topologies

Step 6.5 of the plan (STATUS.md, "Step 6 plan"). Two parts:
- `DebugPixel` honours `DebugPixelInputs.primitive`. The pixel history window's "Debug Pixel" passes
  the primitive of the fragment it's on, so it now debugs that fragment, even one the depth test
  hid, the stencil test failed or the alpha test rejected.
- Pixel history is tested with the other topologies: a fan, line lists and strips, points, point
  sprites, DrawIndexedPrimitiveUP and an instance divisor. 6.4 had only triangle lists and strips.

Primitive IDs themselves came with 6.4. How it works is in STATUS.md under "Debugging pixel
shaders", "Debugging a fragment's primitive". Tested on the commit that adds it (its parent is
4e0dd5501), on Windows 11 with an RTX 4070 Ti (driver 621.24, 32.0.16.2124).

Files in `d3d9_step6_5_debug_primitive/`:
- `tests_x64.txt`, `tests_x86.txt`: the automated tests' output, on the 64-bit and the 32-bit demos.
- `frags.py` and its output `native_fragments.txt`: the native run's fragments of the draws that
  matter here (Basic batch), with the shader output with the alpha test off ("debug").
- `debug_dump.py` and its output `debug_dump.txt`: the pixel history of some of the test's draws,
  each fragment's shader output, and what Debug Pixel gives with each primitive and with none,
  through the python bindings on the test's capture.
- `ui_driver.py`: drives qrenderdoc from its UI thread for the screenshots (6.4's, plus `debug`,
  `end` and `watch` commands; `debug` does what `PixelHistoryView::startDebug` does).
- `01_depth_test_history.png`, `02_debug_hidden_fragment.png`, `03_debug_alpha_rejected.png`: the
  screenshots.

## What changed

- **`d3d9_drawparts.h`** (new). `D3D9DrawParts`, the draw parameters 6.4 kept inside
  `d3d9_pixelhistory.cpp` (`DrawParams` there), moved out so that debugging can draw parts of a
  draw too. It gains `DrawInstance`, one instance's first primitives alone, which `DrawPrefix` now
  uses for the instance it ends in.
- **`d3d9_shaderdebug.cpp`.** With a primitive chosen, the readback is a replacement shader drawing
  the draw's primitives up to the chosen one, from the draw's first vertex (so strips keep their
  windings), with the depth, stencil and alpha tests off (and alpha to coverage). The chosen
  primitive's fragment is then the last one drawn at the pixel, so its inputs are what's read,
  whatever the tests did with it.
  - With instancing the primitive is counted in its instance, as pixel history reports it. So
    it's the primitive of the last instance that reaches the pixel with it, found with occlusion
    queries of each instance alone, from the last, with and without the primitive. D3D11 picks
    the last fragment with the primitive too.
  - A primitive that doesn't reach the pixel, or a draw that can't be drawn in parts (a patch),
    is debugged as if none was chosen, with a warning in the log, as D3D11 does.
  - The device's state is now put back between the attempts at one pixel (the chosen primitive,
    then the original shader, then a replacement). Each changes it. Before, a replacement run
    after the original saw the scissor test the original had turned on.
- **`D3D9_Pixel_History` demo.** New draws in "D3D9 Fragments", at y 62 to 74, each with several
  fragments at a probe:
  - "Fan", from a vertex buffer, folded back so its middle triangle is culled;
  - "Line List" and "Line Strip", with lines crossing the probe and lines not;
  - "Point List" and "Point Sprites" (6 pixels, `POINTSPRITEENABLE`);
  - "Indexed UP Layers", blended layers through DrawIndexedPrimitiveUP;
  - "Instance Divisor", 6 instances with the instance stream's divisor 2;
  - "Alpha Test Layers", the alpha test with a ps_3_0 shader, the middle layer rejected.

  The native run also records, for alpha tested draws, each fragment's shader output with the
  alpha test off: what debugging it should give. That's a new last field of the F lines. 55 probes
  now, 713 events.
- **`D3D9_Pixel_History.py`.** The new draws' fragments are pinned in `DESIGNED_FRAGMENTS`.
  - `check_debug` debugs, at each probe, each colour target draw with several fragments and the
    designed ones, once per primitive (the last fragment with it).
  - The debugged oC0 has to be the shader's native output for that fragment with the alpha test
    off, within 1e-6 relative.
  - Fragments `texkill` discarded have to debug, but have nothing native to compare with.
  - The fan's culled primitive 1 and a primitive 99 have to debug exactly as no primitive does.

## Results

All from the GPU natively (the demo's run without RenderDoc) against RenderDoc's replay.

- **Automated tests.** 20/20 on x64 (`tests_x64.txt`) and 20/20 on the 32-bit demos
  (`tests_x86.txt`). `[d3d9]` unit tests: 20184 assertions in 26 test cases pass. Both solutions
  build with 0 warnings for x64 and x86.
- **Pixel history.** The new draws' fragments are what the native run found, in every value:
  - The fan gives primitives 0 and 2; its culled triangle 1 isn't a fragment.
  - The line list gives 0, 2 and 3 (line 3 is drawn backwards); the line strip gives 0 and 3.
  - The point list gives 0, 2 and 3; the point sprites give 0, 2 and 3. A sprite's TEXCOORD0
    is its sprite coordinate, so each has its own output.
  - The indexed UP layers give 0, 2 and 4, blended.
  - The instance divisor draw gives 6 fragments of primitive 0, two of each colour, so D3D9 does
    honour divisors and `D3D9DrawParts` moves the instance stream on by them.
  - The alpha test layers give 0 passed, 2 discarded, 4 passed.

  Basic batch: 110 histories, 1121 modifications, 22 draws split. Colour Only: 55 histories, 720
  modifications, 18 split. Multisampled: 71 modifications.
- **Debugging fragments with their primitives** (`tests_x64.txt`):

  | Batch | Components bit for bit | Passed | Hidden by depth | Failing stencil | Rejected by the alpha test | Discarded by texkill (not compared) | Not reaching the pixel |
  |---|---|---|---|---|---|---|---|
  | Basic | 168 of 168 | 37 | 2 | 2 | 1 | 3 | 2 |
  | Colour Only | 168 of 168 | 41 | 0 | 0 | 1 | 3 | 2 |

  Debugging took 0.8 s and 1.3 s for each batch (about 50 debugged pixels each). The same on
  the 32-bit demos' captures.
- **`debug_dump.txt`**, from the same capture:
  - "Depth Test" at (275, 258): primitives 0 and 2 are hidden by the depth test. Debugging
    primitives 0 to 4 gives each one's own shader output, (0, 1, 0, 2.75) for primitive 0.
    Debugging with no primitive gives (1, 1, 1, 2.75), primitive 4's, the one the GPU wrote.
  - "Stencil Layers" at (240, 30): primitives 0 and 4 fail the stencil test. Each primitive
    debugs to its own colour.
    - With no primitive the pixel can't be debugged at all. The draw writes stencil, so the
      readback needs a copy of the depth stencil, and an INTZ texture can't be copied
      (5.10's "Not covered"). Without the copy every fragment tests against the stencil as it
      was before the draw, so all three fail.
    - Debugging with the primitive needs no copy, since the tests are off.
  - "Discard Layers" (texkill, ps_2_0) at (256, 30): primitives 2 and 6 are discarded, and
    debugging them gives the colours they would have written, (0, 1, 0, 0.25) and
    (1, 1, 0, 0.25).
  - "Alpha Test Layers" at (336, 70): primitive 2 rejected, debugging gives (0.3, 0.9, 0.3, 0.25),
    its native output with the alpha test off.
  - "Instanced Layers" and "Instance Divisor": primitive 0 debugs to the last instance's colour,
    the last fragment the history lists.
  - "Point Sprites", "Line Strip" and "Fan" debug each primitive to its own output. The fan's
    primitive 1 (culled) and 99 debug as no primitive does.
  - "Texkill ps_1_1" isn't debuggable, primitive or not (ps_1_x, 5.9).
- **UI** (qrenderdoc on the test's capture, driven by `ui_driver.py` on its UI thread, with no
  mouse or keyboard input; the screenshots are of qrenderdoc's window alone):
  - `01_depth_test_history.png`: "Depth Test"'s pixel history, its 5 fragments expanded, with
    primitives 0 and 2 "Depth test failed".
  - `02_debug_hidden_fragment.png`: Debug Pixel as the window's handler does it, with primitive
    0. The viewer's TEXCOORD is (0, 1, 0, 1) and oC0 (0, 1, 0, 2.75), the hidden fragment's,
    not the white fragment the GPU wrote.
  - `03_debug_alpha_rejected.png`: "Alpha Test Layers"' history and Debug Pixel with primitive 2:
    oC0 (0.3, 0.9, 0.3, 0.25), the rejected fragment.

  qrenderdoc's log says which fragment each was: "Debugging pixel (275, 258) at event 1339,
  primitive 0's fragment" and "Debugging pixel (336, 70) at event 2380, primitive 2's fragment".
  The python module used by the tests writes no log here, so the tests' runs don't show these
  lines.

## Unexpected

- The pixel history window labels the alpha test's rejection "Shader executed a discard", as
  `shaderDiscarded` is labelled for every API. D3D9 has no closer flag (6.3 chose it).
- Without a primitive, the stencil layers' pixel can't be debugged (above). That's 5.10's known
  gap for depth stencils StretchRect can't copy. Debugging from the pixel history avoids it.

## Not covered

- ps_1_x: no ps_1_x pixel can be debugged until 5.9, so the plan's "a ps_1_x one" isn't met.
  Its fragments are listed with their primitives, and the debugger says why it can't.
- Fixed function draws: not shaders, so not debuggable.
- Multisampled draws with a primitive: pixel history doesn't split them yet (6.6). From Python,
  `DebugPixel` with a primitive on one reads it as on single sampled targets, with
  `MULTISAMPLEANTIALIAS` FALSE as 5.10 does, untested.
- Choosing an instance: `DebugPixelInputs` has no instance, so an instanced draw's primitive is
  the last instance's at the pixel.
- A wireframe primitive with two fragments at the pixel: the last is read.
- Line and point fragments with `texkill`, patches (not split), lines in wireframe, fans drawn
  with DrawIndexedPrimitive, DrawIndexedPrimitiveUP with 32-bit indices.
- "Go to primitive" from the pixel history: left for 6.7 with the other UI screenshots.
- Other GPUs.
