# Step 6.4: the fragments within a draw

Step 6.4 of the plan (STATUS.md, "Step 6 plan"): pixel history lists a draw's fragments at the
pixel, one modification each, in the order the GPU draws them. Each has:
- its primitive;
- its shader output (colour and depth);
- why it failed, if it did;
- the pixel before and after it.

How it works is in STATUS.md under "Pixel history". Tested on the commit that adds it (its parent is
9cffbc82f), on Windows 11 with an RTX 4070 Ti (driver 32.0.16.2124).

Files in `d3d9_step6_4_fragments/`:
- `tests_x64.txt`, `tests_x86.txt`: the automated tests' output, on the 64-bit and the 32-bit demos.
- `frags.py` and its output `native_fragments.txt`: the native run's fragments for every draw with
  more than one at a probe, read from the demo's reference file (the 255 of "Many Instances"
  shortened).
- `frag_dump.py` and its output `hist_dump.txt`: pixel histories of the test's capture with every
  fragment's values, and how long each took, printed through the python bindings.
- `ui_driver.py`: drives qrenderdoc from its UI thread for the screenshots (6.3's, plus an `expand`
  command).
- `01_depth_test_fragments.png`, `02_stencil_layers.png`, `03_discard_layers.png`,
  `04_many_instances.png`: the screenshots.

## What changed

- **`d3d9_pixelhistory.cpp`.** A draw that reaches the pixel shader at the pixel is split into
  fragments: one per primitive that reaches it there (culling and clip planes on).
  - **Finding the primitives.** They're found by bisecting the draw's primitives, counting what the
    first n of them reach at the pixel with an occlusion query. The first n are drawn instance by
    instance, as D3D9 draws them (6.1). The draw's parameters come from its chunk, and DrawPrimitiveUP
    data from the copy kept at load.
  - **For each fragment:**
    - the pixel is put back as it was before the draw, exactly;
    - the primitives up to its own are drawn with the draw's own state, scissored to the pixel,
      inside an occlusion query, and the pixel is read. That's its postMod, with blending, depth
      and stencil all seeing the fragments before it. Its preMod is the one before's postMod.
      It passed if the query counts one more than for the fragment before;
    - the same primitives drawn with the shader and no depth or stencil test count whether the
      shader discarded it (texkill, the alpha test, alpha to coverage);
    - its shader output: they're drawn again into a float target at the target's index, with
      blending off, colour writes on, and the depth test ALWAYS writing depth.
  - **Depth or stencil.** A fragment that wasn't discarded and didn't pass failed the depth test
    if its depth doesn't pass the draw's ZFUNC against the stored depth before it, and otherwise
    the stencil test.
  - **At most 255 fragments** are listed, as on the other APIs: past that, the last one stands for
    the rest.
  - **Single fragments.** A draw with one fragment keeps the draw's own failure and values, and gets
    its shader output and primitive.
  - **`primitiveID`** is the primitive in its instance, as `SV_PrimitiveID` counts.
- **`d3d9_depth.cpp`.**
  - `WriteDepthStencilPixel` writes one pixel of a depth stencil back exactly as
    `ReadDepthStencilPixel` read it. It's a draw scissored to the pixel, outputting
    `oDepth = depth(l)` with the readback's own formula and ZFUNC ALWAYS, and replacing the stencil.
    Lockable formats are locked.
  - `ReadDepthStencilPixel` gives the stored integer too.
  - The targets for reading single pixels are kept between reads.
- **The demo `D3D9_Pixel_History`:**
  - **Native ground truth.** Every draw has a function drawing its first n primitives. Natively,
    the batch's steps are kept so they can be repeated from its start. For each draw and probe it
    records each fragment:
    - its primitive (the counts of the first n primitives growing);
    - whether the shader kept it;
    - its shader output (float target, scratch INTZ depth stencil);
    - the pixel after it, with several fragments. The batch is repeated from its start and the
      primitives up to it drawn, scissored to the probe, inside an occlusion query.

    This doesn't use RenderDoc's way of putting the pixel back.
  - **New "D3D9 Fragments" draws:** blended layers, stencil layers, texkill layers (ps_2_0), fixed
    function alpha test layers, a folded strip, 4 instanced layers, and 300 instances. They're in
    the single sampled batches, with 7 more probes.
- **The test `D3D9_Pixel_History.py`** compares every listed fragment with the native run's, and a
  table says which fragments each draw with several is made to have.

## What the GPU did natively

From `native_fragments.txt` (each fragment's primitive, result, shader output colour and depth,
and the pixel after it). In the Basic batch:

```
Basic        Depth Test               (275, 258) stages 6,5,5,5,5,5,4,4: 5 fragments
    prim 0    depth     out [0.0, 1.0, 0.0, 2.75] 0.97  after ff00ffff 0.95 0
    prim 1    passed    out [1.0, 1.0, 0.0, 2.75] 0.2  after ffff00ff 0.2 0
    prim 2    depth     out [1.0, 0.0, 0.0, 2.75] 0.3  after ffff00ff 0.2 0
    prim 3    passed    out [0.0, 0.0, 1.0, 2.75] 0.1  after 0000ffff 0.1 0
    prim 4    passed    out [1.0, 1.0, 1.0, 2.75] 0.05000002  after ffffffff 0.05000002 0
Basic        Blend Layers             (224, 30) stages 3,3,3,3,3,3,3,3: 3 fragments
    prim 0    passed    out [1.0, 0.0, 0.0, 0.5] 0.5000001  after 991a1abf 1 0
    prim 2    passed    out [0.0, 1.0, 0.0, 0.5] 0.5000001  after 4d8c0d9f 1 0
    prim 4    passed    out [0.0, 0.0, 1.0, 0.5] 0.5000001  after 2746868f 1 0
Basic        Stencil Layers           (240, 30) stages 3,3,3,3,3,3,3,0: 3 fragments
    prim 0    stencil   out [1.0, 0.0, 0.0, 1.0] 0.5000001  after 333333ff 1 1
    prim 2    passed    out [0.0, 1.0, 0.0, 1.0] 0.5000001  after 00ff00ff 1 2
    prim 4    stencil   out [0.0, 0.0, 1.0, 1.0] 0.5000001  after 00ff00ff 1 3
Basic        Folded Strip             (288, 30) stages 3,2,2,2,2,2,2,2: 2 fragments
    prim 0    passed    out [0.9, 0.2, 0.2, 1.0] 0.5000001  after e53333ff 1 0
    prim 3    passed    out [0.3167, 0.2, 0.7833, 1.0] 0.5000001  after 5133c8ff 1 0
Basic        Many Instances           (242, 54) stages 300,300,300,300,300,300,300,300: 255 fragments
```

Each draw did what it was made to:
- **Depth Test.** The shared test's draw has the fragments upstream's `Pixel_History` expects of
  D3D11: primitives 0 to 4, with 0 and 2 failing the depth test against the fragments before
  them in the same draw. Primitive 5 is culled, so it isn't a fragment.
- **Blend Layers.** Each half transparent square blends onto the one before.
- **Stencil Layers.** Stencil EQUAL 1, incremented whether a fragment passes or fails: the first
  fails (0), the second passes (1), and the third fails (2). Only the draw's own fragments change
  the stencil, so this needs each fragment to see the ones before it. D3D11's way, which replaces
  the stencil test with its own counting, can't show it.
- **Discard Layers and Alpha Test Layers FF.** Alternate fragments are discarded, with no output,
  and leave the pixel as it was.
- **Folded Strip.** Triangle 3, an odd one of the strip, covers the probe facing forwards after
  triangle 2 faced away. Drawn on its own from its own first vertex, it would face the other way
  (6.1), so it's found by drawing the strip from its start.
- **Instanced Layers and Many Instances.** Instance by instance, with the colour read from the
  instance data. 300 instances give 300 fragments at the probe, listed as 255.

Three things were new:
- **"300 Instances" draws its triangle once.** The shared test's instanced draw sets 300 instances,
  but natively it leaves one fragment at (60, 50), the same with or without RenderDoc. Its vertex
  shader reads nothing from the instance stream. The new instanced draws, whose shader does, give
  one fragment per instance. So upstream's shared check of 1 + 255 modifications at (60, 50) won't
  hold for D3D9 until the demo's draw reads its instance data (6.7).
- **Exact stencil per fragment.** The stencil after each fragment is known exactly, not -2
  ("unknown") as on D3D11. Upstream's shared `check_modifs_consistent` expects -2 between a
  draw's fragments, so 6.7 has to decide between reporting it and that check.
- **Shader output depth.** The shader output's depth is the depth stencil's stored value: 0.97 is
  reported as the D24 level nearest it.

## Automated tests

`D3D9_Pixel_History` now checks every draw that reaches the pixel shader at a probe, fragment by
fragment, against the native run:
- the number of fragments;
- each fragment's index and primitive;
- why it failed (none, shaderDiscarded, depthTestFailed or stencilTestFailed);
- its shader output, bit for bit: colour, depth within 1e-7, stencil -2 with a depth stencil;
  nothing (zeros, -1) when discarded;
- the pixel before (the fragment before's after) and after it: colour bit for bit, depth within
  1e-7, stencil exactly;
- with one fragment, the native result agrees with the draw's stage counts;
- the last fragment's pixel is the draw's.

Draws that reach no pixel shader there, clears, copies, and draws to the multisampled target are
one modification each, checked as in 6.3, with no shader output and no primitive. A table in the
test pins each designed draw's fragments, as (primitive, result), per batch, and the native run
has to agree.

From `tests_x64.txt`:

```
** Basic: 94 pixel histories list 1078 modifications, each with the colour, depth and stencil the GPU had natively before and after it (depth within 0), in 10.4s
** Basic: 14 draws are split into the fragments they have natively, with their primitives and shader outputs
** Basic: the draws and fragments listed failed as they did natively: backfaceCulled 2, depthTestFailed 14, passed 940, scissorClipped 1, shaderDiscarded 11, stencilTestFailed 8, viewClipped 1
** Colour Only: 47 pixel histories list 686 modifications, ... (depth within 0), in 5.1s
** Colour Only: 10 draws are split into the fragments they have natively, with their primitives and shader outputs
** Multisampled: 47 pixel histories list 63 modifications, ... in 0.9s
## Tests complete summary: 20 passed out of 20 run from 211 total in 0:02:08.085343 ##
```

"14 draws are split" counts histories of draws with several fragments:
- the colour target: Depth Test, Overflowing, Per-Fragment discarding and the 7 fragment tests;
- the depth stencil: the four of those that use depth or stencil.

Every fragment's values matched the native run exactly: colours and shader outputs bit for bit,
and depths within 0.

All 20 D3D9 tests (and `D3D11_D3DPERF_Markers`) pass on x64 and on the 32-bit demos
(`tests_x86.txt`, 20 of 20, the captures recorded as `Windows x86 32-bit`). The `[d3d9]` unit
tests pass: 20184 assertions in 26 test cases.

## How long it takes

From `hist_dump.txt` (python bindings, the test's capture):

| Pixel | 6.3 | 6.4 |
|---|---|---|
| (60, 130): the 300 single-fragment draws | 0.48 s | 0.78 s |
| (242, 54): 255 fragments of one draw | - | 0.54 s |
| The Depth Test draw's pixel, 7 modifications | - | 0.11 s |
| Other pixels | | 0.07 to 0.08 s |

Each draw's one fragment now also gets its shader output and primitive: a few more queries, a draw
into the float target, a depth read, and the depth stencil's pixel written back. Keeping the
single pixel read's targets made every depth read cheaper. Before that, the 300 draws took 1.5 s.

## Builds

`renderdoc.sln` and `demos.sln`, Development x64 and x86: 0 warnings, 0 errors. Changed files are
formatted with clang-format 15.

## The UI (RenderDoc)

qrenderdoc on the test's capture, driven by `ui_driver.py` on the UI thread, with no mouse or
keyboard input. The pixel history window lists a draw with several fragments as one row with "N
Fragments touching pixel", which expands into them. qrenderdoc's Python has no PySide2, so the
script's `expand` finds the window's tree with MiniQtHelper and calls `QTreeView::expandAll` on it
in the process. Failed fragments are the red rows, with the reason under the primitive. The
columns are Shader Out and Tex After.
- `01_depth_test_fragments.png`, Basic (275, 258) at "Depth Test":
  - primitives 0 and 2 say "Depth test failed", with shader outputs (0, 1, 0, 2.75) depth 0.97 and
    (1, 0, 0, 2.75) depth 0.30;
  - primitives 1 and 3 pass;
  - "Background" before it is its one fragment, primitive 0.
- `02_stencil_layers.png`, Basic (240, 30): primitives 0 and 4 say "Stencil test failed", 2
  passes, and the stencil after each is 0x01, 0x02, 0x03.
- `03_discard_layers.png`, Basic (256, 30): primitives 2 and 6 say "Shader executed a discard" with
  no output (D: -), and the pixel stays as the fragment before left it.
- `04_many_instances.png`, Basic (242, 54): "255 Fragments touching pixel", each blending its
  instance's colour onto the one before. Every fragment says "Primitive 0": the API has no field
  for the instance.

## Not covered

- **Multisampled targets** are still one modification per draw, with no shader output (6.6).
- **Depth stencils that can't be written back exactly** aren't split: D32, which is read to
  24 bits, and D24FS8, which can't be read.
- **Patches** (DrawRectPatch, DrawTriPatch) aren't split.
- **A primitive with more than one fragment at a pixel** (lines of a wireframe triangle meeting
  there) is one fragment, since prefixes can't tell them apart. Not tested.
- **The instance** isn't reported, only the primitive in it.
- **Depth or stencil for a failed fragment** is decided by comparing its depth with the stored one.
  When both tests are on and both would fail, it's reported as the depth test, which comes first.
- **Not tested:**
  - alpha to coverage, fog and `D3DZB_USEW` in the shader output;
  - render targets at an index other than 0;
  - DrawIndexedPrimitiveUP split into fragments;
  - fans, lines and points: 6.5 tests the topologies.
- **Debugging a fragment.** `DebugPixel` ignoring the primitive is 6.5.
- **Other GPUs.**
