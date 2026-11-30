# Step 6.6: pixel history's formats and targets

Step 6.6 of the plan (STATUS.md, "Step 6 plan"): pixel history on every render target format,
mip levels and cube faces of render target textures, depth stencil formats, multisampled targets
and sRGB writes. Tested on the commit that adds it (its parent is 3c18b2800), on Windows 11 with an
RTX 4070 Ti (driver 621.24, 32.0.16.2124).

Files in `d3d9_step6_6_formats_targets/`:
- `d3d9_pixel_history_probe66.cpp` and its output `probe66.txt`: the native probe run first. It's a
  demo, `D3D9_Pixel_History_Probe66`, built into `demos_x64.exe` for the run and taken out again,
  as 6.1's was. To run it again, copy it into `util/test/demos/d3d9/`, add it to `demos.vcxproj`,
  build, and run `demos_x64.exe D3D9_Pixel_History_Probe66` with `PROBE_OUT` set.
- `tests_x64.txt`, `tests_x86.txt`: the automated tests' output, on the 64-bit and 32-bit demos.
- `ui_driver.py`: drives qrenderdoc from its UI thread for the screenshots (6.5's, with the history
  of the bound level or face and a chosen sample, and markers found inside a batch).
- `01_msaa_partial.png`, `02_mip_level_colorfill.png`, `03_a8_blend_layers.png`,
  `04_msaa_sample1_masked.png`: the screenshots, of qrenderdoc's window alone.

## What the GPU does (the probe)

All from the GPU, natively.

- **Formats.** Every render target format here (A8R8G8B8, X8R8G8B8, R5G6B5, X1R5G5B5,
  A2R10G10B10, A2B10G10R10, A16B16G16R16, G16R16, R16F, G16R16F, A16B16G16R16F, R32F, G32R32F,
  A32B32G32R32F, A8, L8, L16) blends. All but A8 and X1R5G5B5 can be 4x multisampled.
- **A8, L8 and L16** have no system memory surfaces (6.1), but they do have system memory
  *textures*. GetRenderTargetData into one's level reads them exactly: 0 of 256 values differ for
  each, filled through UpdateTexture. A 1x1 StretchRect, then GetRenderTargetData, gives 0 of 16
  different. Sampling them also gives v / 255 or v / 65535 exactly, but isn't needed.
- **A multisampled pixel kept and put back.** A 1x1 StretchRect from a 4x target's pixel into a 1x1
  4x target of the same format works, and so does one back again.
  - It keeps each sample. The pixel was half white and half black, sample by sample, and was then
    overwritten and put back. A per sample MIN with 0.25 afterwards resolves to the same as on an
    untouched copy: 0x20 for A8R8G8B8, 0.125 for A16B16G16R16F and A32B32G32R32F. If the samples
    had become their average, it would be 0.25.
  - Putting back from a same sized 4x copy with a rect fails (E_FAIL).
- **Where a 4x target's pixel shader runs.** The texture coordinates were the screen position, so
  the output says where the shader ran. With pixel (5, 7)'s centre at (5, 7):

  | Coverage | Samples | Where it ran |
  |---|---|---|
  | Fully covered | 4 | (5.0, 7.0), the same as on a single sampled target (to the 6 decimals printed) |
  | Centre covered, an edge at x 4.9 | 2 | (5.0016, 7.0), the same as on a single sampled target (to the 6 decimals printed) |
  | Centre not covered, an edge at x 5.1 | 2 | (4.9984, 7.0) |
  | Centre not covered, an edge at y 7.2 | 1 | (5.0, 7.0008) |
  | `MULTISAMPLEMASK` 0x1 | 1 | (4.875, 6.625), at the sample |
  | `MULTISAMPLEMASK` 0x8 | 1 | (5.125, 7.375), at the sample |

  The fragments that don't cover the centre have no output on a single sampled target at all.
- **Depth stencils.** D16, D24S8 and D24X8 exist as surfaces and textures, and 4x multisampled.
  INTZ isn't multisampled.

What follows from it:
- A8, L8 and L16 are read through a 1x1 system memory texture.
- A multisampled draw can be split: the pixel is kept with a 1x1 multisampled copy.
- A fragment's shader output can be read single sampled when it covers the centre, and is unknown
  otherwise.

## What changed

- **`d3d9_pixelhistory.cpp`.**
  - **The pixel reader** falls back to a 1x1 system memory texture's level for formats with no
    system memory surface (A8, L8, L16). Before, those pixels read as 0 and their draws weren't
    split.
  - **Multisampled targets.** The reader keeps the pixel in a 1x1 multisampled target, and draws
    on them are split as on single sampled ones, with the counts in samples. Only draws that don't
    use the depth stencil are split there: its samples can't be put back. It's still read for each
    fragment, but not written back.
  - **Shader outputs on multisampled targets.** A fragment's output is drawn into the single sampled
    float target, with the depth stencil unbound. It's valid when the fragment's primitive covers
    the pixel centre: an occlusion query on that target grows with it. Otherwise it's unknown
    (`shaderOut` invalid), as it is under a sample mask.
  - **A chosen sample** (`sub.sample` on a multisampled target) sets `sampleMasked` when the draw's
    sample mask leaves it out, as D3D11 decides. With all samples (~0) the mask fails a draw where
    it leaves nothing, as before. The values are resolved either way.
- **`d3d9_device_serialise.cpp`.** ColorFill now records the level or face it fills
  (`copyDestinationSubresource`), as the copies do. Without it, pixel history compared mip level
  1's ColorFill against level 0 and didn't list it, which the new mip level batch found.
- **`PixelHistoryView.cpp`** (qrenderdoc, every API). A8 targets' values are shown as "A:", their
  alpha, with grey swatches, as the texture viewer shows A8. It showed "R: 0.00" for every value,
  which screenshot 3 found before the fix.
- **`D3D9_Pixel_History` demo.**
  - **25 batches,** up from 3:
    - one per other render target format (the 16 above), mip level 1 of a texture twice the
      size, the -Y face of a cube, and A8R8G8B8 with sRGB writes. Each has the clear, blended,
      texkill, instanced, partly covering and alpha tested layers, and a Clear with rects;
    - the mip level and the cube face also have ColorFill, StretchRect and UpdateSurface into
      them, then a Clear and a ColorFill of the texture's other level or face, which mustn't be
      listed;
    - one per depth stencil format (D16, D24S8, D24X8 surfaces), with the draws that use it:
      depth and stencil writes, the background, the shared "Depth Test" draw, stencil layers and
      two-sided stencil (where there's stencil), and blended layers.
  - **The multisampled batch** now has the fragment draws too. "Partial Coverage" has a middle
    layer from x 320.1, which covers two of pixel (320, 30)'s four samples but not its centre.
  - **Native recording.**
    - The colour is recorded as the stored bytes, read through a system memory texture of the
      format.
    - Depth stencils that can't be sampled are read with the depth test, bit by bit. At the end of
      the basic batch this is checked against sampling its INTZ texture: 56 of 56 probes agree.
    - A multisampled fragment's shader output is recorded only when it covers the pixel centre.
  - 56 probes, 906 events.
- **`D3D9_Pixel_History.py`.**
  - It decodes each probe's stored bytes as RenderDoc decodes the format, and compares bit for bit.
  - It takes the history of the bound level or face.
  - It expects an unknown shader output where natively there's none.
  - It checks samples 0 to 3, and all samples, at "Sample Mask 5".
  - The designed failures and fragments are looked up per batch: by name, then by whether the
    batch has stencil or depth. Debugging fragments runs on every single sampled batch.

## Results

All against the GPU's native run.

- **Automated tests.** 20/20 on x64 (`tests_x64.txt`) and 20/20 on the 32-bit demos
  (`tests_x86.txt`). The `[d3d9]` unit tests pass: 20184 assertions in 26 test cases. Both
  solutions build with 0 warnings for x64 and x86.
- **`D3D9_Pixel_History` on x64.** It took 2:45 (3:58 on the 32-bit demos).
  - 1624 pixel histories list 3896 modifications. Each modification's colour before and after is
    the GPU's bit for bit, its depth is the GPU's exactly, and its stencil too.
  - 165 draws are split into the fragments they have natively. Each fragment has the native
    primitive, failure, shader output and the pixel after it.
  - Debugging those fragments with their primitives gives 1296 of 1296 output components bit for
    bit.

  Per batch:

  | Batch | Histories | Modifications | Draws split | Debugged components bit for bit |
  |---|---|---|---|---|
  | Basic (INTZ) | 112 | 1128 | 23 | 176 of 176 |
  | Colour Only | 56 | 726 | 19 | 176 of 176 |
  | Multisampled (4x) | 56 + the sample checks | 103 | 17 | not debugged |
  | Each of the 16 formats | 56 | 76 | 5 | 44 of 44 |
  | Mip Level 1, Cube Face | 56 | 80 | 5 | 44 of 44 |
  | sRGB Writes | 56 | 76 | 5 | 44 of 44 |
  | Depth D16, Depth D24X8 | 112 | 159 | 3 | 32 of 32 |
  | Depth D24S8 | 112 | 169 | 5 | 44 of 44 |

  - On the multisampled batch, "Partial Coverage" has fragments of primitives 0, 2 and 4 at
    (320, 30). Primitive 2's shader output is unknown, as natively it covers samples but not the
    centre. Single sampled batches have 0 and 4.
  - Choosing sample 1 or 3 at "Sample Mask 5" (0x5) marks the draw masked. Samples 0 and 2 and all
    samples don't. The values are the resolved ones each time.
  - The depth batches debug fragments the depth test hid (2 each), and on D24S8 fragments failing
    the stencil test (2).
- **UI** (qrenderdoc on the test's capture, driven by `ui_driver.py` on its UI thread, with no mouse
  or keyboard input):
  - `01_msaa_partial.png`: the 4x batch's "Partial Coverage" history at (320, 30). Its three
    fragments are primitives 0, 2 and 4, and primitive 2's shader output is "Unavailable".
  - `02_mip_level_colorfill.png`: mip level 1's history at (370, 30), at the event that fills
    level 0. It lists the clear and the ColorFill into level 1, and not the Clear or ColorFill of
    level 0.
  - `03_a8_blend_layers.png`: the A8 batch's blended layers at (224, 30). The values show as "A:",
    ending at 0.56078 as in the texture viewer (after the `PixelHistoryView.cpp` fix).
  - `04_msaa_sample1_masked.png`: "Sample Mask 5" with sample 1 chosen, "Masked by SampleMask".

## Unexpected

- **ColorFill's subresource** wasn't recorded, so pixel history didn't list a mip level's
  ColorFill. Fixed here.
- **A8 in the pixel history window** showed the red channel on every API. Fixed in
  `PixelHistoryView.cpp`.
- **Stencil without stencil bits.** A shader output's stencil on a depth stencil without stencil
  (D16, D24X8) is "none" (-1), not "unknown" (-2), which the test first expected. The driver's -1
  is right: there's no stencil.
- **A fragment that doesn't cover the pixel centre** is shaded at the centre on a 4x target. Its
  output can't be read single sampled, and a 4x float target's resolve averages it with the other
  samples. So it's reported unknown rather than guessed.

## Not covered

- Multisampled draws that use the depth stencil: one modification each, as before, since a
  multisampled depth stencil's samples can't be put back. No multisampled depth stencil is in the
  demo.
- D32 and D24FS8 depth stencils, which can't be written back exactly, aren't split. D32 isn't in
  the demo.
- Debugging fragments on multisampled targets with a primitive: the test doesn't debug them.
- Per sample values, which D3D9 can't read.
- X8 bits and sRGB decoding: values are the stored bytes, as pick pixel decodes them.
- Other GPUs.
