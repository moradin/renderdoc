# Step 6.7: finishing pixel history

Step 6.7 of the plan (STATUS.md, "Step 6 plan"), the last of step 6:
- upstream's shared pixel history checks;
- a blend test like `D3D12_Blend_Pixel_History`;
- the docs;
- UI screenshots of the history, Debug Pixel and Go to primitive;
- how long a busy pixel takes.

Tested on the commit that adds it (its parent is 8ceab3e5f), on Windows 11 with an RTX 4070 Ti
(driver 621.24, 32.0.16.2124).

Files in `d3d9_step6_7_finishing/`:
- `tests_x64.txt`, `tests_x86.txt`: the automated tests' output, on the 64-bit and 32-bit demos.
- `ui_driver.py`: drives qrenderdoc from its UI thread for the screenshots. It's 6.6's, with
  "Go to primitive" (`goto`) and going to an event (`eid`) added.
- `01_depth_test_fragments.png`, `02_debug_pixel_primitive2.png`, `03_go_to_primitive3.png`,
  `04_blend_busy_pixel.png`: the screenshots, of qrenderdoc's window alone.

## Upstream's shared checks

`rdtest.Pixel_History` (`util/test/rdtest/shared/Pixel_History.py`) is what D3D11, D3D12, GL and
Vulkan run on their `*_Pixel_History` demos. `D3D9_Pixel_History`'s demo has the same batch of
draws, markers and vertices where D3D9 has the feature, in its Basic (A8R8G8B8 with INTZ) and
Colour Only batches. So the D3D9 test now runs the shared checks on those two, before its own
checks against the native run.

Run first on 6.6's capture, they found:

| What | Why | Done |
|---|---|---|
| A draw that isn't split had shader output depth 0 and stencil 0, where none (-1) is expected without a depth stencil | The driver marked the output unknown (`SetInvalid`) but left the zeros it started with | Fixed: -1 |
| "Unbound Shader" isn't `unboundPS` | D3D9 can't tell a draw without pixel output from one with (a 6.2 decision) | Declared in the test |
| "Simple Test" at (340, 145) isn't listed as depth clipped | Depth clipping can't be turned off on D3D9 (6.1) | Declared in the test |
| The stencil between a draw's fragments isn't unknown (-2) | D3D9 knows it exactly (6.4) | Declared: the test checks it's known and chains from one fragment to the next instead |
| "300 Instances" has 1 fragment at (60, 50), not 300 | D3D9 draws an instanced draw whose shader reads nothing from the instance stream once (6.4) | The demo's draw now reads its instance data, zeros |
| "Sample Colouring" outputs green, not red | D3D11's shader colours by `SV_SampleIndex`, which D3D9 doesn't have | The demo draws it in sample 0's colour, red, the only sample on single sampled targets |
| "No Output Shader" isn't in the demo, and the shared checks fail on that | D3D9 has no pixel shaders without output | The shared checks skip it where a demo has none, as they already do the compute write |

The declared differences are in `D3D9_Pixel_History.py`, which adjusts what the shared checks
expect before they compare: it drops `unboundPS`, the depth clipped event, and the unknown stencil
(expecting it known instead).

## The blend test

`D3D9_Blend` is a port of `D3D12_Blend`. A triangle of colour 1/255 is drawn into an
A32B32G32R32F render target texture, blended with ONE + ONE for colour and ONE + ZERO for alpha:
- 31 red triangles in draws of 1, 2, 4, 8 and 16;
- 255 green in one draw;
- 512 blue in one draw;
- after a clear, all 783 in one draw.

`D3D9_Blend_Pixel_History` is upstream's `D3D12_Blend_Pixel_History`, with two additions: it logs
how long the history took, and checks the last value against the replay's.

Its first run found the second difference from the other APIs. Past 255 fragments, D3D9 listed the
draw's last primitive (511) as the 255th. D3D11, D3D12 and Vulkan list the first 255, and give
the 255th the draw's value after it. D3D9 now does the same, and the fragment bisection stops once
it has found 255. The native recording in `D3D9_Pixel_History` follows, so its test still compares
every fragment with the GPU's.

## Results

All from RenderDoc, compared with the GPU's native run where it says so.

- **Automated tests.** 21/21 on x64 (`tests_x64.txt`) and 21/21 on the 32-bit demos
  (`tests_x86.txt`): the 20 from before, and `D3D9_Blend_Pixel_History`. The `[d3d9]` unit tests
  pass: 20184 assertions in 26 test cases. Both solutions build with 0 warnings for x64 and x86.
  The suites ran before a comment in `d3d9_pixelhistory.cpp` was reworded; both builds were
  rebuilt after it, with no warnings.
- **Upstream's shared checks.** They pass on Basic (2.8s) and Colour Only (1.8s), on both runs.
- **`D3D9_Pixel_History`**, against the native run. It took 1:47 on x64, down from 6.6's 2:45,
  since finding fragments now stops at 255.
  - 1624 pixel histories list 4658 modifications, each with the GPU's colour bit for bit, and its
    depth and stencil, before and after it. 6.6 had 3896: the 762 more are "300 Instances", now
    255 fragments at (60, 50) on Basic's two targets and on Colour Only.
  - 168 draws are split into the fragments they have natively (165 in 6.6).
  - Debugging fragments with their primitives gives 1288 of 1288 output components bit for bit.
    Many Instances' and 300 Instances' primitive 0 aren't compared any more (4 components fewer
    on Basic and on Colour Only): debugging gives the last instance at the pixel, 299, which is
    past the 255 listed and natively isn't recorded.
- **`D3D9_Blend_Pixel_History`.** At (200, 150): 798 modifications from 10 events (2 clears and
  8 draws, so 796 fragments). Each has the primitive, shader output and value after it upstream
  expects, within a 256th. The draws with more than 255 fragments list 255, the last with the
  draw's value. The history took 0.3s on x64 and on the 32-bit demos, and its last value is the
  replay's, (16/255, 1, 512/255, 1).
- **UI** (qrenderdoc on the tests' captures, driven by `ui_driver.py` on its UI thread, with no
  mouse or keyboard input):
  - `01_depth_test_fragments.png`: Basic's "Depth Test" at (275, 258). Its five fragments are
    primitives 0 to 4; 0 and 2 failed the depth test. Each has its shader output and depth, and the
    stencil after it (0x00) rather than "?". The shader output's stencil is "?", since shaders
    don't output it.
  - `02_debug_pixel_primitive2.png`: Debug Pixel at (275, 258) with primitive 2, the fragment the
    depth test hid, as the window's menu does it. It ends with oC0 (1, 0, 0, 2.75), primitive 2's
    shader output in the history.
  - `03_go_to_primitive3.png`: "Go to primitive 3", as the window's menu does it. The mesh viewer's
    VS Input is scrolled to vertex 9, primitive 3's first, at depth 0.10, as the history shows.
  - `04_blend_busy_pixel.png`: the blend capture's pixel (200, 150), its history open at the clear
    and the red draws. qrenderdoc listed its 798 modifications in 0.46s.

## Unexpected

- **The unknown shader output's depth and stencil.** A draw that isn't split had them 0, not -1,
  since `SetInvalid` only marks the colour. Fixed.
- **Past 255 fragments,** D3D9's choice in 6.4 (the 255th being the last primitive) wasn't what the
  other APIs do. Fixed to match them. With instancing, that means debugging a fragment of the
  255th's primitive gives the last instance at the pixel, which may be past the 255 listed: the
  instance a fragment came from isn't reported (a limitation from 6.4).
- **Faster.** Stopping the bisection at 255 fragments cut `D3D9_Pixel_History` from 2:45 to 1:47,
  though it now lists 762 more modifications.

## Not covered

- What upstream's shared checks expect that D3D9 can't do: `unboundPS`, depth clipping, "No Output
  Shader", and per sample shader outputs ("Sample Colouring" on a multisampled target; the shared
  draws aren't in the multisampled batch, whose sample masks `D3D9_Pixel_History` checks itself).
- The blend test's values aren't compared with the GPU's native ones, as upstream's aren't: they're
  sums of 1/255 in float, which upstream checks within a 256th. `D3D9_Pixel_History` compares
  blending with the GPU's bit for bit.
- A busy pixel in a real game: the blend pixel's frame has 10 events. A history's cost is mostly
  per fragment, and per event the frame is replayed only up to it once.
- Other GPUs.
