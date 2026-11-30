# D3D9 support status

D3D9 support is being built in phases on this fork. Upstream RenderDoc removed its D3D9 stub in 2023,
so none of this is upstream.

The Windows test reports this file refers to (`d3d9_*.md`, with their screenshots and logs) are in
[`test_reports/`](test_reports).

| Phase | What | State |
|---|---|---|
| 0 | Driver project restored on current upstream, overlay working | Done |
| 1 | Every object wrapped, bindings tracked, state blocks, Reset | Done, Reset needs more testing |
| 2a | Captures written: every call serialised, resource creation records, structured export | Done, tested with `D3D9_Simple_Triangle` |
| 2b | Full device state at frame start (render/sampler/texture stage states, transforms, lights, constants...) | Done, tested with `D3D9_Frame_Start_State` |
| 2c | Resource contents: Lock tracking, shadow copies of D3DPOOL_DEFAULT data, initial contents | Done, tested with `D3D9_Resource_Contents` |
| 2d | Edge cases: Reset/device loss mid-capture, state block contents, D3DPERF markers in captures, depth stencil read back, GDI drawing, front buffer copies, locks spanning the capture start | Done, tested with `D3D9_Capture_Edge_Cases` and `D3D9_Reset_Capture`; device loss needs a real game |
| 3a | Replay: loading captures, replaying to any event, the event list, resource descriptions, reading texture and buffer data | Tested from Python and the UI on Windows (`d3d9_phase3_report.md`, `d3d9_phase3_retest*.md`) |
| 3b | Texture viewer and buffers: displaying every D3D9 format, pick pixel, min/max, histogram, mesh viewer inputs | Tested from Python and the UI on Windows (same reports) |
| 3c | D3D9 pipeline state, with its own UI panel and Python bindings | Tested from Python and the UI panel on Windows (same reports) |
| 3d | Shaders: SM1-3 disassembly, reflection from the constant table | Tested on Windows against fxc's disassembly, and in the UI's shader viewer (same reports) |
| 3e | Texture viewer overlays | Tested from Python and the UI on Windows (`d3d9_phase3e_test.md`, `d3d9_phase3e_retest.md`), triangle size included. Quad overdraw isn't supported (no UAVs in D3D9) and shows no overlay |
| 3e | Mesh output (post-transform vertices, VS Out) | Tested from Python and the UI on Windows (`d3d9_phase3e_retest2.md`): all 18 checks pass, including vs_1_1, flow control, loops, FFP lighting, texgen and fog |

## Remaining work

Open items from the last test round:

- Locks of part of an ATI1/ATI2 level aren't tested (see the texture viewer's known gaps).

The plan, in order. The estimates are working days at the pace so far, from when the coding and
the testing were on separate machines.

| # | Work | Estimate | Notes |
|---|---|---|---|
| 1 | ~~**Automated tests:** turn the `util/test/d3d9_*_check.py` scripts into tests in upstream's framework (`util/test/rdtest`, `util/test/tests/`), so that `run_tests.py` runs the demos, captures them and checks them~~ | 1 | Done, see "Automated tests" below. Run them after every change |
| 2 | ~~**32-bit programs:** an x86 build that captures 32-bit programs, replayed in the x64 UI, then fixing what breaks~~ | 1-1.5 | Done, see "32-bit programs" below. Nothing in the driver needed fixing. A real 32-bit game is still to test |
| 2b | **Memory at capture:** cap the copies of textures uploaded to D3DPOOL_DEFAULT, spill them to disk, or keep them only while a capture is pending | 0.5-1 | Matters mostly for 32-bit games |
| 3 | **Small features** | 2-3 | |
| | ~~GPU duration and samples passed counters (timestamp and occlusion queries)~~ | 0.5 | Done, see "GPU counters" below |
| | ~~Resource usage list (what each event binds, recorded during replay)~~ | 0.5 | Done, see "Resource usage" below |
| | ~~Debug messages: the D3D9 debug runtime doesn't run on Windows 8 and later, so report failed calls (`D3DERR_INVALIDCALL` and similar) instead~~ | 0.5 | Done, see "Debug messages" below |
| | ~~Custom display shaders in the texture viewer~~ | 0.5-1 | Done, see "Custom display shaders" below |
| 4 | ~~**Shader editing and replacement**, including Edit Generated Stub~~ | 1.5-2 | Done, see "Shader editing" below |
| 5 | ~~**Shader debugging**~~ | 5-8 (about 11 sessions) | Done but for three chunks, see "Step 5 plan" below: closed on 2026-11-27 without 5.9 (ps_1_x pixels) and the optional 5.12-5.13 (HLSL source), which are put off with notes for picking them up ("Put off from step 5") |
| 6 | ~~**Pixel history:** which draws touched the pixel (occlusion queries per event), which primitive wrote it (drawing one primitive at a time, since D3D9 has no primitive ID), values before and after (`GetRenderTargetData`), depth (the existing bisection), and debugging the pixel (step 5)~~ | 3-5 (about 7 sessions) | Done, in 7 chunks, see "Step 6 plan" and "Pixel history" below. Finished on 2026-11-30 (`d3d9_step6_7_finishing.md`) |
| 7 | **Remote replay:** display textures through the proxy | 1-2 | Parked: not worth it for now. Mostly mapping D3D9 formats onto the proxy's D3D11 textures |
| 8 | **Limitations worth fixing**, in this order, before steps 5 and 6 | 3-4 | |
| | ~~Alpha test and discard in the overlays~~ | 1 | Done, see "Overlays" below (`d3d9_step8_overlays.md`). Alpha tested and clipped geometry (foliage, fences, sprites) is everywhere in D3D9 games |
| | ~~Saving DXT textures as PNG~~ | 0.5 | Done, see "Texture viewer" below (`d3d9_step8_dxt_png.md`). Most game textures are DXT |
| | ~~Saving UpdateTexture dirty regions in captures~~ | 0.5 | Done, see "Dirty regions" below (`d3d9_step8_dirty_regions.md`). Texture streaming. Changed the capture format to version 0x2 |
| | ~~vs_3_0 outputs that pack two semantics into one register~~ | 0.5 | Done, see "Packed vs_3_0 outputs" below (`d3d9_step8_packed_outputs.md`) |
| | ~~`texldl` filtering~~ | 0.5 | Done, see "texldl filtering" below (`d3d9_step8_texldl_filtering.md`). Early SM3 GPUs could only point sample vertex textures, so many games do |
| | ~~D24 at a depth of 0.375~~ | 0.25 | Done, see "Known gaps in resource contents" below (`d3d9_step8_d24_levels.md`). Two D24 levels were never written back, which only matters to an EQUAL test. Changed the capture format to version 0x3 |
| | ~~`SetLOD` on managed textures~~ | 0.25 (took about 1) | Done, see "Replay device and SetLOD" below (`d3d9_step8_setlod.md`). Replay ignored it, which changes the pixels of every draw sampling such a texture. Captures from plain D3D9 devices now replay on a plain D3D9 device, where it works. Changed the capture format to version 0x4 |
| | P8 palettes | 0.5 | Parked: not worth it, since current GPUs can't sample P8 or A8P8. On the RTX 4070 Ti, P8 and A8P8 textures can only be made in D3DPOOL_SCRATCH, and offscreen plain surfaces in any pool, so nothing on it ever samples them. A quick probe found the reference rasterizer (`d3dref9.dll`, D3DDEVTYPE_REF) does: the colour comes from the current palette, and alpha from `peFlags` (P8, fixed function only; ps_2_0 gave 1) or the texture (A8P8). That device could be the native reference if this is picked up. `SetCurrentTexturePalette` with a number above 65535 crashes inside d3d9 |

Before step 5, two small shader items:

| Work | Estimate | Notes |
|---|---|---|
| ~~Check the shader parser and constant table against the compiler~~ | 0.5 | Done, see "Shaders" below (`d3d9_ctab_check.md`). Default values were read wrongly for arrays and structs |
| ~~Edited shaders keep their constant table~~ | 0.5 | Done, see "Shader editing" below (`d3d9_edit_ctab.md`). An edited disassembly's constants were named by register (`c12`) instead of by name |

### Step 5 plan

Shader debugging, in chunks that each fit one session. Each ends working, with its own commit,
report, STATUS.md update, push and master fast-forward. All of it is replay-side, so the automated
tests run x64 only; the builds stay at 0 warnings for x64 and x86.

Where it starts from:
- **Already there:** the vertex shader interpreter in `d3d9_vs_emulate.cpp` runs every vs_1_1 to
  vs_3_0 instruction and gives VS Out, which is checked against the GPU. The bytecode parser,
  reflection and disassembler are done and checked against the compiler.
- **Missing:** Vertex shaders can be debugged since 5.2, with names, call stacks and flags since
  5.3. Since 5.5 and 5.6, ps_1_1 to ps_3_0 shaders run in their own interpreter
  (`d3d9_ps_emulate.cpp`), and since 5.7 `DebugPixel` debugs ps_2_0 to ps_3_0 shaders, with inputs
  read from the GPU, since 5.8 lookups and transcendentals made on the GPU, and since 5.10 the
  fragment the GPU wrote. 5.11 documented it (`docs/how/how_debug_shader.rst`) and checked it
  from Python and the UI. Step 5 was closed after that, with ps_1_x pixels (5.9) and HLSL source
  (5.12-5.13) put off ("Put off from step 5" below).
- **Already works for any driver:** qrenderdoc's shader viewer, "Debug this vertex", "Debug
  pixel", and the tests' `process_trace`. The driver returns a `ShaderDebugTrace` with the starting
  state, the steps with what each changed, and each instruction's disassembly line
  (`instInfo[].lineInfo.disassemblyLine`).
- **D3D11's way, followed for pixels:** read the pixel shader's inputs and their derivatives from
  the GPU, run the shader on the CPU for the 2x2 quad, sample textures on the GPU. D3D9 has no
  UAVs, so inputs come back through float render targets instead.

| # | Chunk | Done when |
|---|---|---|
| 5.1 | ~~**Prepare the interpreter for stepping** (nothing visible changes): split `VSEmulator::Execute` so it runs one instruction at a time and records what changed, keeping a fast path without recording for mesh output; the disassembler records each instruction's line~~ | Done, see "Stepping the interpreter" below (`d3d9_step5_1_stepping.md`). Unit tests check the steps and the line mapping; the 18 automated tests still pass (VS Out unchanged); mesh output on a big draw is no slower in Release (about 5% faster), but 4-6% slower in the unoptimised Development build |
| 5.2 | ~~**`DebugVertex` with registers:** `d3d9_shaderdebug.cpp` with `DebugVertex`, `ContinueDebug` and `FreeDebugger`, taking inputs, constants and textures from VS Out's snapshot. Inputs, `r#`, `a0`, `aL`, `p0` and outputs, named by register. `shaderDebugging` on; pixel shaders and fixed function draws say why they can't be debugged. A new `D3D9_Shader_Debug_Zoo` demo and test (modelled on `D3D11_Shader_Debug_Zoo`) with one vertex shader per model~~ | Done, see "Debugging vertex shaders" below (`d3d9_step5_2_debug_vertex.md`). Every vertex of the zoo's vs_1_1, vs_2_0, vs_2_x, vs_3_0 and instanced vs_3_0 draws ends with VS Out's values exactly and passes `process_trace`; UI screenshots of "Debug this Vertex" |
| 5.3 | ~~**Names, flow control and UI for vertex shaders:** constants named from the constant table (struct and array members), `def` literals marked, a call stack for `call`/`ret`, flags for `texldl` samples and NaN/Inf. Zoo shaders with loops, `rep`, `break`, calls, predicates, relative addressing and `texldl`~~ | Done, see "Debugging vertex shaders" below (`d3d9_step5_3_names_flow.md`). The zoo test checks the names, call stacks and flags; UI screenshots of the constants, watches, the Callstack panel and an infinity. Also fixed qrenderdoc showing a TRUE boolean constant as a constant block |
| 5.4 | ~~**Native probes** (a probe and a report, no driver change): `vPos`'s pixel centre (whole or +0.5) and `vFace`'s values; ps_1_x's clamp range, `texcoord` clamping and `cnd` on 1_1-1_3; `dsx`/`dsy` per quad or per pixel; colour input precision and clamping; `texldd` against `texld`'s own LOD; `rcp`, `rsq`, `exp`, `log`, `sincos`, `pow` against the C library; reading inputs back with a replacement pixel shader, and which fragment it picks with alpha test or `texkill`~~ | Done, see "What the GPU does with pixel shaders" below (`d3d9_step5_4_native_probes.md`) |
| 5.5 | ~~**ps_2_0-ps_3_0 interpreter** (portable, unit tested): pixel registers, `texld`/`texldp`/`texldb`/`texldd` through a sampling callback, `texkill`, `dsx`/`dsy`, `cmp`, `dp2add`, the 2x2 quad in lockstep~~ | Done, see "Pixel shader interpreter" below (`d3d9_step5_5_ps_interpreter.md`). 26 compiled ps_2_0, ps_2_x and ps_3_0 cases match the GPU's outputs and discards: bit for bit without transcendentals, within 1.6e-6 relative with them (5.1e-6 for the trigonometry) |
| 5.6 | ~~**ps_1_x interpreter** (portable, unit tested): `texcoord`, `tex`, `texbem`/`texbeml`, `texreg2*`, the `texm3x2*`/`texm3x3*` families, `texdp3*`, `texdepth`, `bem`, ps_1_4's `texcrd`/`texld`/`phase`, co-issue, the ps_1_x modifiers, `cnd`, and the clamps 5.4 measured (constants, `texcoord`, the output; no range limit)~~ | Done, see "Pixel shader interpreter" below (`d3d9_step5_6_ps1_interpreter.md`). 29 assembled ps_1_1-1_4 cases match the GPU's r0 and discards bit for bit, but for two values 1 ulp apart through `rcp` |
| 5.7 | ~~**`DebugPixel`, inputs from the GPU:** redraw the event with a generated pixel shader writing the original's inputs and their `dsx`/`dsy` to float32 targets, scissored to the quad (ps_2_x for ps_1_x/2_x originals, since ps_2_0 has no `dsx`; ps_3_0 with the original's declarations for ps_3_0); `vPos` computed, `vFace` read with `cmp`; the quad's other pixels from the derivatives. Debugging on for ps_2_0/3_0 shaders that don't sample; those that do say why not yet~~ | Done, see "Debugging pixel shaders" below (`d3d9_step5_7_debug_pixel.md`). 21 pixels of the zoo's ps_2_0, ps_2_x and ps_3_0 draws: the replay's pixels are the GPU's bit for bit, and the debugger's `oC#` are too in 109 of 140 components; the others are within 2.8e-6, where the driver fused a `mul` and an `add` the bytecode has apart. `oDepth` matches the D24 target. The quad's other pixels aren't extrapolated: ps_3_0 reads them exactly, and so does ps_2_x where the same primitive covers them |
| 5.8 | ~~**Sampling on the GPU:** each sample is a one-pixel `texldd`/`texldl`/`texldb` draw with the original texture and sampler state, cached. Transcendentals on the GPU too, since 5.4 found they differ~~ | Done, see "Debugging pixel shaders" below (`d3d9_step5_8_gpu_sampling.md`). Not one-pixel `texldd` draws: a quad's `texld`, `texldp` or `texldb` is one draw of its four coordinates into a 2x2 target with the same instruction, so the GPU works out the derivatives itself. 77 pixels of 11 zoo draws that look up (2D, cube and volume textures, mips, anisotropic, border, sRGB, `SetLOD`, a D24S8 shadow map, unbound samplers, `texldp`, `texldb`, `texldd`, `texldl`): the debugger's outputs are the GPU's bit for bit, all 588 components. Transcendentals of inputs are too; in an HLSL draw 4 of 56 components aren't, where the driver works out their arguments its own way |
| 5.9 | **ps_1_x end to end, and the texture viewer:** ps_1_1-1_4 debugging on, texture addressing through 5.8's sampling; fixed function pixel stages say why they can't be debugged | ps_1_x zoo draws pass; UI screenshots of "Debug" in the texture viewer stepping a ps_1_x and a ps_3_0 shader. **Put off** (the fixed function part is done: it says why). Notes in "Put off from step 5" below; the ps_3_0 screenshots were taken in 5.11 |
| 5.10 | ~~**Which fragment, and edge cases:** for ps_2_0 and later, the original shader with its inputs written to extra targets, so its own `texkill` and alpha test pick the fragment (5.4); multisampling (pixel centre, sample 0), point sprites, centroid~~ | Done, see "Debugging pixel shaders" below (`d3d9_step5_10_which_fragment.md`). Also a copy of the depth stencil, so one draw's fragments test against each other as they did. 8 zoo draws (depth writes with `texkill`, `texkill`, the alpha test on float and A8R8G8B8 targets, stencil writes, point sprites, centroid, a 4x multisampled target): the debugger's outputs are the GPU's bit for bit at all 56 pixels, where 5.8's way gets 4 of the 35 pixels of the five draws whose layers it can't tell apart. Multisampled draws: the fragment covering the pixel centre, read with `MULTISAMPLEANTIALIAS` FALSE (not sample 0: masking to one sample moves the shading there). D3D9 has no multiple render targets with multisampling, so a replacement reads those, and `texkill` and the alpha test don't choose |
| 5.11 | ~~**Finishing:** a D3D9 section in `docs/how/how_debug_shader.rst`, README, STATUS.md, the Python bindings checked~~ | Done, see "From Python and the UI" below (`d3d9_step5_11_finishing.md`). The docs page lists D3D9 and has a section on it. A whole vertex and pixel session through the bindings alone passes in python 3.14 and in qrenderdoc's 3.6 with the same output, and in the UI (breakpoints, Run, watches, the call stack, a lookup, outputs against VS Out and the GPU). Nothing needed fixing |
| 5.12 | *Optional:* **HLSL source probe:** compile SM2/SM3 with `D3DXSHADER_DEBUG` (fxc `/Zi`), dump its comment blocks, work out the undocumented format | A report on the format. **Put off**, notes in "Put off from step 5" below |
| 5.13 | *Optional:* **HLSL source debugging:** instructions mapped to file and line, variables to registers, so the viewer steps through HLSL | The zoo has a `/Zi` shader whose steps show its source lines and variables. **Put off**, notes in "Put off from step 5" below |

Order: 5.4 comes before 5.5-5.10. 5.5 and 5.6 don't depend on each other; both come before 5.7.
Step 6 (pixel history) reuses 5.7-5.10.

#### Put off from step 5

Step 5 was closed on 2026-11-27 without 5.9, 5.12 and 5.13, at the user's choice. These notes are
for picking them up: what's already in place, what's left, and what isn't known yet. None of it
has been started.

##### 5.9: debugging ps_1_x pixel shaders

About one or two sessions. Most of the parts were built along the way, and are unit tested but
never run together on a ps_1_x draw:

- **The interpreter** (5.6) runs ps_1_1 to ps_1_4, matching the GPU's r0 and discards bit for bit
  in 29 assembled cases (`d3d9_ps1_test_data.h`). The texture stage state it needs comes in
  `PSStageState` (bump matrix, luminance scale and offset, `D3DTTFF_PROJECTED`), an array of
  `NumTextureStages` passed to `PSQuad::Start`, where NULL means D3D9's defaults.
- **Reading the inputs:** `BuildInputReadback` with `ReadbackShader::Replacement` builds ps_1_x's
  readback from the `t#` and `v#` it reads (unit test "ps_1_x: the colours and coordinates read",
  `[psdebug]`). The original-with-reading shader refuses ps_1_x, since r0 is its only output, so
  ps_1_x always gets the replacement. The quad's other pixels come as for ps_2_x: the readback is
  ps_2_x, with `dsx` and `dsy`, drawn again at the neighbours.
- **Lookups:** `PSInstructionSamples` lists ps_1_x's texture instructions, and
  `GPULookups::SampleQuad` (`d3d9_shaderdebug.cpp`) gives their samples (type `Unknown`, as ps_1_x
  declares no samplers) the type of the texture bound to the stage (`BoundType`). The quad's four
  coordinates, as the instruction worked them out (bumped, reflected, projected), are looked up
  with `texld` in one 2x2 draw, so the GPU works out the derivatives of those coordinates. The
  divides go to the GPU's `rcp` through `Transcendental`.
- **Fixed function pixel processing** already says why it can't be debugged ("fixed function pixel
  processing isn't a shader", `d3d9_shaderdebug.cpp`), which was 5.9's other part.

What's left:

1. **Turn it on:** `PixelShaderDebuggable` (`d3d9_ps_debug.cpp`) refuses `prog.version.IsSM1()`
   with "Debugging ps_1_x pixel shaders isn't supported yet".
2. **Fill `PSStageState`** for each stage from the device at the event:
   `D3DTSS_BUMPENVMAT00`, `01`, `10` and `11`, `D3DTSS_BUMPENVLSCALE` and `BUMPENVLOFFSET` (floats
   stored as DWORD bits), and `D3DTSS_TEXTURETRANSFORMFLAGS` & `D3DTTFF_PROJECTED`. `DebugPixel`
   passes NULL in both places now: the GPU pass's `run.Start(..., NULL)` and
   `debugger->Begin(..., NULL)`. Keep the array in the debugger's owner data with the constants,
   since the UI steps later, with the replay elsewhere.
3. **The zoo** (`D3D9_Shader_Debug_Zoo`) has one ps_1_x draw, "ps_1_1" (`mov r0, v0`), and its test
   checks that it *can't* be debugged; that check turns around. The new draws should cover:
   - ps_1_1 `tex` with `texcoord`;
   - `texbem` and `texbeml` with a bump matrix, on a signed bump map (V8U8 or Q8W8V8U8, which 5.6's
     float textures didn't cover);
   - `texm3x2tex`, `texm3x3tex` on a cube map, `texm3x3spec`, `texreg2ar` and `texreg2gb`;
   - ps_1_2/1_3 `texdp3tex`; `texdepth` or `texm3x2depth` (depth written);
   - ps_1_4 `texcrd` and `texld` with `phase`, and `bem`;
   - a co-issued pair, `cnd`, `texkill`, `D3DTTFF_PROJECTED`, and one draw with the alpha test.

   Check each pixel's oC0 against the native run, as the other draws do, and run `process_trace`.
   r0 is clamped to [0, 1], so the zoo's float targets compare exactly.
4. **The UI:** the texture viewer's Debug on a ps_1_x draw, with screenshots of stepping, the
   `texcoord#` inputs, the `t#` registers, a co-issued pair as one step, and `phase`.
5. **Docs:** `docs/how/how_debug_shader.rst`'s D3D9 section and the README's "What's missing" say
   ps_1_x can't be debugged. `debug_api.py` in the 5.11 report checks the same; it's a record of
   that run, so leave it.

Not known yet, or risks:

- **Which fragment.** A replacement reads ps_1_x, so a fragment that `texkill` or the alpha test
  rejected can be the one debugged (5.4: 6 of 27 right with the alpha test). The log already says
  which way each pixel was read. One idea, not tried: draw the original ps_1_x first, with its
  alpha test and `texkill`, into the depth copy with depth writes on, then the replacement with
  `D3DCMP_EQUAL` against that. 5.4's depth EQUAL redraw got 12 of 27, through fragments at equal
  depths, so it would need measuring. Translating ps_1_x to ps_2_x for the readback is the other
  way, but the texture instructions have no direct equivalents.
- `texdepth` and `texm3x2depth` write a depth the replacement doesn't, so a draw writing depth
  tests its readback at the interpolated depth.
- The level and anisotropy the GPU picks for a computed coordinate (`texbem`, `texm3x*`) from the
  quad's four coordinates, against what it picked for the draw: expected to match, as `texld` did
  in 5.8, but not measured. Mips and filtering weren't in 5.6's ps_1_x tests.
- Projection with fixed function vertex processing (texture transforms, `D3DTSS_TEXCOORDINDEX`)
  isn't tested; the readback reads whatever coordinates arrive, so it should only matter to
  `D3DTTFF_PROJECTED`.

##### 5.12: what `/Zi` puts in SM2/SM3 bytecode

How D3D11 does HLSL debugging, and what of it can be reused:

- fxc's `/Zi` writes an SPDB chunk into the DXBC container: a whole PDB (MSF format) with the
  source files and their text, a file and line per instruction, inlined functions' call stacks,
  and each local's registers over ranges of instructions.
  `renderdoc/driver/shaders/dxbc/dxbc_spdb.cpp` reads it (`dxbc_sdbg.cpp` the older SDBG chunk);
  both implement `DXBC::IDebugInfo` (`dxbc_common.h`: `Files`, `GetLineInfo`, `GetCallstack`,
  `GetLocals`), and `dxbc_debug.cpp` turns that into the reflection's `debugInfo.files` and the
  trace's `instInfo[].lineInfo` and `instInfo[].sourceVars`.
- **Reusable:** everything after that. The shader viewer, source stepping, locals and watches only
  read the trace and the reflection, whatever the API.
- **Not reusable:** the parser. SM2/SM3 bytecode isn't a DXBC container and has no SPDB.
  Compiling the source again for SM4 to get one doesn't help: its instructions and registers
  aren't the D3D9 shader's.
- D3D9's `/Zi` information is in comment tokens, like the constant table: believed to be a comment
  whose four character code is `DBUG`, but not checked here, and not documented. The bytecode
  parser already keeps every comment (`Program::comments` and `Program::FindComment(fourcc)`,
  `d3d9_bytecode.h`), so only the format is missing.

The probe (a report, no driver change), kept next to the 5.4 probes and not in `demos.vcxproj`:

- **Compilers:** d3dcompiler_47 (D3DCompile with `D3DCOMPILE_DEBUG`, and the Windows SDK's fxc
  `/Zi`). D3DX9's `D3DXCompileShader` (d3dx9_43.dll) only if it's already installed: don't
  download it. D3D9-era games were built with D3DX9's compiler or older fxc, so the format may
  differ by compiler; record which writes what.
- **Shaders:** vs_2_0, vs_3_0, ps_2_0 and ps_3_0, with a function in an `#include` file, inlined
  functions, locals, a struct, an array, a loop, a branch, a sampler, and a variable that moves
  between registers. Each compiled with and without `/Zi`, and with and without `/Od`.
- **Method:** dump every comment (code, length, hex), diff with and without `/Zi`, then change one
  thing at a time (rename a variable, move a line, add a file) to map the fields.
- **Questions:**
  - Does `/Zi` change the instructions (with `/Od` the same on both sides)?
  - Is the source text in it, or only file names? Without the text, files are found on disk, as
    D3D11 does through the shader search paths.
  - Is there a file and line per instruction, and are instructions counted with or without
    comments, `dcl` and `def`?
  - Are variables mapped to registers, per range of instructions? Are inlined calls recorded?
  - Which flags strip it (`/Qstrip_debug`, D3DX9's flags)? CreateVertexShader and
    CreatePixelShader take it, so games could ship it, but rarely do.
- **Outcome:** the format, and what 5.13 can do with it. If d3dcompiler_47 writes nothing for
  SM2/SM3, 5.13 would only help shaders from older compilers: decide then whether it's worth it.

##### 5.13: stepping through HLSL

Depends on 5.12. With the format known:

- **A parser** in the D3D9 driver, reading the comment from `Program` (portable, unit tested on
  5.12's compiled shaders, in the way `d3d9_ctab_test_data.h` tests the constant table).
- **The reflection** (`d3d9_shader_reflect.cpp`): `debugInfo.files` (name and text, from the
  comment if it has the text, otherwise from disk), `sourceDebugInformation` true, encoding HLSL,
  the entry point, and `compileFlags` if they're recorded. That may also give the shader editor
  the HLSL source to edit: shader editing already compiles vs_1_1 to ps_3_0 HLSL with D3DCompile
  (`d3d9_shaderedit.cpp`); check it.
- **The trace** (`StepDebugger` in `d3d9_vs_debug.h`, used by the vertex and pixel debuggers):
  each `instInfo[i].lineInfo`'s file, lines and column; its call stack from inlined calls if
  they're recorded; and `instInfo[i].sourceVars`, the locals valid at that instruction, each
  component mapped to `r#`, `v#`, `c#` or `o#` components, as `dxbc_debug.cpp` does from
  `GetLocals`.
- The viewer should then show the HLSL and step it by line, with nothing changed in qrenderdoc;
  check that.
- **Done when:** the zoo has a `/Zi` vertex and pixel shader, its test checks their lines and
  variables, and UI screenshots show HLSL being stepped.
- **Worth knowing:** shipped games rarely keep `/Zi` information, so this mostly helps people
  debugging their own builds.

#### What the GPU does with pixel shaders

Measured natively in 5.4 (`d3d9_step5_4_native_probes.md`) on the RTX 4070 Ti, and the
decisions they lead to:

- **5.5, ps_2_0 to ps_3_0 arithmetic:**
  - fp32 everywhere; `_pp` changes nothing on the GPU, so it's ignored.
  - Denormal inputs act as a zero of the same sign in every arithmetic instruction, and denormal
    results are flushed to ±0. `mov` keeps them.
  - 0 × anything (∞ and NaN too) is +0 in `mul`, `mad`, `dp3`, `dp4`, `lrp` and `nrm`.
  - `mad` is fused (`fmaf`, bit for bit).
  - `dp3`/`dp4` round the first product and `fmaf` the rest in component order.
  - `dp2add` is `fmaf(a.y, b.y, a.x * b.x) + c`, and `lrp` is `fmaf(s0, s1 - s2, s2)`.
  - The driver also fused a separate `mul` and `add`. The interpreter can't know where it does
    that, so tests allow a small relative difference. (5.5's compiled shaders showed none.)
  - `min`/`max` return the other operand when one is NaN, with -0 below +0.
  - `cmp` counts -0 as ≥ 0. `log(0)` is -∞, not the -FLT_MAX the vertex interpreter uses.
  - The transcendentals are close to the C library, but not exact:
    - `rcp` within 1 ulp, `rsq`, `exp` and `log` within 2 (`log` near 1 within 1.8e-7);
    - `pow` within 163 ulps;
    - `sincos` within 3.8e-7 for |x| ≤ π and 9.5e-6 up to 100, but up to 0.49 beyond.
  - So they go through a callback like sampling, with C library defaults and the GPU's special
    cases.
- **5.6, ps_1_x:**
  - Registers are fp32 with no range limit (values over 10^6 survive, despite
    PixelShader1xMaxValue 65504).
  - Constants are clamped to [-1, 1] when read, and r0 to [0, 1] when written.
  - `texcoord` clamps to [0, 1]; `texcrd`, `tex` and `texld` don't.
  - Modifiers don't clamp, except `_sat`. Source modifiers apply after the constant clamp.
  - `cnd` takes src1 when the condition is > 0.5 (at fp32, in 1_1-1_3 and 1_4), and `cmp` when it
    is ≥ 0.
  - Measured in 5.6 (`d3d9_step5_6_ps1_interpreter.md`): `texcoord` clamps w too; `texkill` tests
    x, y and z of the coordinate (1_1-1_3) or register (1_4), not w; a co-issued pair reads
    before either half writes; `D3DTTFF_PROJECTED` makes 1_1-1_3's `tex` divide by w whatever
    the count (with a vertex shader), and 1_4 ignores it; `texbeml`'s luminance is clamped to
    [0, 1] and scales all four channels; `texm3x3spec`'s eye constant isn't clamped; `_dw` is a
    multiply by `rcp`.
- **5.7, inputs:**
  - Done in 5.7, see "Debugging pixel shaders" below. Measured on the way: the driver fuses a
    `mul` and the `add` after it in ps_2_0 and ps_2_x too, not only in ps_3_0
    (`d3d9_step5_7_debug_pixel.md`).
  - Pixel (x, y) samples its inputs at the whole screen position (x, y), D3D9's rule; coverage
    follows the top-left rule with those centres.
  - `vPos` is (x, y) exactly, relative to the render target, not the viewport, so it's computed.
  - `vFace` can only be a condition. It is exactly +1 for triangles clockwise on screen and -1
    otherwise, whatever the cull or fill mode, and +1 for lines and points; it's read with `cmp`.
  - Colours are full fp32 and interpolated exactly like texcoords, perspective included. A
    vs_2_0's `oD#` arrive clamped to [0, 1]; ps_3_0's COLOR inputs aren't clamped. Flat shading
    flattens colours, ps_3_0's too, but not texcoords. The replacement reads what the original
    saw, as long as it declares the same inputs.
  - Derivatives are per 2x2 quad: `dsx` from the top row and `dsy` from the left column, in ps_2_x
    and ps_3_0. Helper pixels (outside the triangle or the scissor) run with extrapolated inputs.
    So the quad's other pixels come from the debugged pixel's own value and derivatives, never
    from the target, which another triangle may have written. (5.7 does better: ps_3_0 reads the
    neighbours' inputs in the pixel itself, and ps_2_x reads them at the neighbours, taking them
    only where their derivatives are the pixel's, so the same primitive covered them.)
  - This GPU has ps_2_x with gradient instructions (PS20Caps 0x1f, 32 temps, 512 slots); the
    replacement for non-ps_3_0 shaders is ps_2_x.
- **5.8, sampling:**
  - A one-pixel `texldd` draw with the coordinate and derivatives as constants matches `texld`
    bit for bit in 54 of 56 sampler and mapping combinations, including LOD bias and
    `MAXMIPLEVEL`.
  - Anisotropic filtering on a rotated mapping is the exception: 44 of 4,096 pixels, in whole
    quads, are 1/128 of a level apart.
  - Unbound samplers read (1, 1, 1, 1) for 2D and (0, 0, 0, 0) for cube and volume; the GPU draw
    gives that as is.
  - Done in 5.8, see "Debugging pixel shaders" below. Because of the anisotropic exception, a
    quad's implicit lookups are made with its four coordinates and the shader's own instruction
    instead, which is exact by construction (`d3d9_step5_8_gpu_sampling.md`). Measured on the way:
    - The zoo's unbound 2D and cube samplers read (0, 0, 0, 1), not the (1, 1, 1, 1) and
      (0, 0, 0, 0) above, with other sampler states: what an unbound sampler gives isn't fixed,
      and the GPU draw gives whichever it is.
    - The GPU's `rcp`, `rsq`, `exp`, `log`, `pow` and `sincos` of inputs as they are, drawn again
      on the same values, are what the shader got, bit for bit. In compiled HLSL, the driver may
      work out their arguments another way than the bytecode: with fxc's `mad`, `frc` and `mad`
      reducing `sincos`'s argument, 2 of 7 pixels were an ulp or two off, so `sin` of 0.1 was 50
      ulps off.
    - An instruction can read only one constant register (`cmp r1, r0.x, c1, c0` is rejected),
      and one input register (`pow r1.z, v1.w, v0.z` too).
- **5.10, which fragment:**
  - For each of 9 depth, texkill and alpha test cases in ps_2_0, ps_2_x and ps_3_0, the original
    shader with its inputs also written to extra render targets read the fragment the GPU wrote:
    27 of 27.
  - A plain replacement with alpha test off got 6 of 27, and a depth EQUAL redraw 12, with 6 wrong
    and 9 not possible.
  - So for ps_2_0 and later the original runs with outputs appended (moved up to ps_2_x for
    `dsx`), keeping its oC0 format, since the alpha test compares at the target format's precision
    (on A8R8G8B8 it passes 128 from 127.56/255, not 127.5).
  - ps_1_x can't have extra outputs: it gets the plain replacement, and a fragment rejected by
    texkill or the alpha test isn't covered for it.
  - Done in 5.10, see "Debugging pixel shaders" below. Measured on the way
    (`d3d9_step5_10_which_fragment.md`, its `msaa.txt`):
    - 5.4's redraws had the draw's own depth writes, so one draw's fragments tested against each
      other: the readback needs a copy of the depth stencil. StretchRect copies one, multisampled
      too, outside a scene.
    - Multisampled targets (2x, 4x and 8x, and NONMASKABLE with 4 levels, for A32B32G32R32F,
      A16B16G16R16F, A8R8G8B8 and D24S8): a fully covered pixel is shaded once, at its centre.
      A resolve gives it exactly, but -0 and denormals come back +0.
    - `MULTISAMPLEMASK` with one sample makes the driver shade at that sample instead (2x, 4x and
      8x's first four; 8x's other four at the centre), so it can't read a pixel's inputs.
      `MULTISAMPLEANTIALIAS` FALSE shades at the centre, covers by the centre, writes every sample
      and still tests the depth of each.
    - D3D9 has no multiple render targets with multisampling: such a draw writes nothing, and the
      runtime says nothing.
    - Point sprites replace every texture coordinate set with the sprite's, not only TEXCOORD0.
- **Not probed:**
  - other GPUs;
  - vertex shader arithmetic: the same rules need checking there before 5.5 shares an ALU;
  - ps_2_0's arithmetic on its own (the arithmetic ran as ps_3_0);
  - `texldp`/`texldb` and cube or volume `texldd`;
  - derivatives in flow control;
  - centroid inputs in a partly covered multisampled pixel (5.10's probe masked to one sample,
    which moves the shading).

Risks:
- **Which fragment is debugged.** D3D9 has no primitive ID. A redraw with the draw's depth and
  stencil state and alpha test off debugs the last fragment that passed the depth test; with alpha
  test, `texkill` or `clip` that may not be the one that wrote the pixel. 5.4 found that the
  original shader with its inputs written to extra targets picks the right one (ps_2_0 and later),
  which 5.10 does. ps_1_x and multisampled draws stay a risk: a replacement reads them.
- **Where the pixel centre is:** measured in 5.4: at whole coordinates, as D3D9 documents.
- **Precision:** the CPU runs full fp32. The GPU ignores `_pp`. Its transcendentals differ in the
  last bits (5.8 runs them on the GPU), and the driver may fuse a `mul` and an `add`, or work out
  a transcendental's argument its own way; the tests compare within a stated tolerance and report
  each difference.
- **Changes outside the driver:** none planned. Any qrenderdoc change goes in the README.

Left out: fixed function debugging (not a shader, though its emulation could be shown as one
later), software vertex processing's different sampling, each sample of a multisampled pixel,
other GPUs, and real games' shaders (the user tests those).

Left out on purpose:

- **Quad overdraw:** it needs UAVs, which D3D9 doesn't have.
- **Each sample of a multisampled colour target:** D3D9 can't read individual samples.
- **D24FS8 and `D3DMULTISAMPLE_NONMASKABLE` depth stencil readback:** both are rare.
- **Full 32-bit D32 depth readback:** it's kept to 24 bits.
- **Fixed function N-patches and displacement mapping:** both are rare.
- **More than 8 fixed function lights:** drivers rarely allow more than 8 anyway.

Outside this plan:

- **Real games:** the user tests these.
- **Other GPUs:** AMD and Intel may round the depth readback differently, and may sample ATI2's
  blue differently.
- **Upstream merges:** about half a day each time.

### Step 6 plan

Pixel history, in chunks that each fit one session, ending as step 5's did (commit, report,
STATUS.md, push, master). Approved on 2026-11-27.

**What the API asks for.** `PixelHistory(events, target, x, y, sub, typeCast)`
(`D3D9Replay::PixelHistory` is a stub returning nothing, and `APIProperties.pixelHistory` is off).
The replay controller passes the target's write events up to the current one from `GetUsage`
(step 3): draws (`ColorTarget`, `DepthStencilTarget`), `Clear` (Clear and ColorFill), the copies
(StretchRect, UpdateSurface, UpdateTexture) and `GenMips`; it drops `CPUWrite`. The driver returns
a `PixelModification` per fragment, in event order: `preMod`, `shaderOut` and `postMod` (colour,
depth, stencil, with -1 for none and -2 for unknown), `fragIndex`, `primitiveID` (`~0U` for
unknown), `unboundPS`, `directShaderWrite`, and why a fragment failed (`backfaceCulled`,
`scissorClipped`, `shaderDiscarded`, `depthTestFailed`, `stencilTestFailed`, `sampleMasked`,
`depthClipped`, `viewClipped`). The pixel history window groups fragments by event, shows the
values and why each failed, offers "Debug Pixel" with the fragment's primitive in
`DebugPixelInputs.primitive`, and "Go to primitive".

**How D3D11 does it** (`d3d11_pixelhistory.cpp`), and what D3D9 does instead:

| D3D11 | D3D9 |
|---|---|
| Pixel values copied into UAV buffers by a compute shader | A 1x1 StretchRect of the target's pixel into a target of the same format, then GetRenderTargetData, decoded as pick pixel does (`d3d9_pixel.cpp`). Multisampled targets resolved; other textures through `ReadSubresource` |
| Depth and stencil from a typeless SRV copy of the depth buffer | The depth and stencil tests (`d3d9_depth.cpp`'s bisection), scissored to the pixel |
| Which events touched the pixel: an occlusion predicate with a fixed colour shader, cull and depth clip off, a 1x1 scissor, depth, stencil and writes off | The same with `D3DQUERYTYPE_OCCLUSION`, alpha test and clip planes off too, and a fixed colour shader of the vertex shader's model (vs_3_0 needs ps_3_0), as the overlays do; fixed function too |
| Why it failed: an occlusion query per test, turning back on one of cull, depth clip, scissor, the shader's discard, depth, stencil | The same, with D3D9's own: the alpha test and `texkill` (`shaderDiscarded`), two-sided stencil, user clip planes, `MULTISAMPLEMASK` (`sampleMasked`, on the CPU). No depth clip disable: `D3DRS_CLIPPING` FALSE isn't one (6.1) |
| Fragments in a draw: stencil INCR_SAT on a scratch depth stencil counts them (at most 255), then stencil EQUAL with ref N keeps fragment N, for its `shaderOut` (blending off, float target) and the `postMod` after it | The same: D3D9 has stencil, INCR_SAT and two-sided stencil. Each fragment's `postMod` from a fresh replay to the event, so blending accumulates right (D3D11 doesn't, and its test has no blending) |
| `primitiveID` from `SV_PrimitiveID` | No primitive ID in D3D9. Found by bisecting the draw's primitive range with occlusion queries: fragment N is from the primitive p where the primitives before p make at most N fragments and those up to p more. `log2(primitives)` draws per fragment, per instance range. DrawPrimitiveUP's vertices are in the capture, so its ranges can be drawn too |
| Debugging a fragment: `DebugPixel` with the primitive | D3D9's `DebugPixel` ignores the primitive (step 5). With it, the readback draws only that primitive, which also picks the right fragment for ps_1_x and fragments rejected by `texkill` or the alpha test, where step 5 can't |

| # | Chunk | Done when |
|---|---|---|
| 6.1 | ~~**Native probe** (a probe and a report, no driver change): an occlusion query scissored to one pixel counts its fragments (and samples, multisampled); a 1x1 StretchRect of each render target format copies it bit for bit, and a multisampled one resolves it; a draw of part of a primitive range covers the same pixels with the same values as the whole draw, for each topology, DrawPrimitiveUP and instancing; stencil INCR_SAT counts fragments in primitive order; whether Clear and ColorFill honour the scissor and viewport; whether `D3DRS_CLIPPING` FALSE stops depth clipping; user clip planes; sRGB writes~~ | Done, see "What the GPU does for pixel history" below (`d3d9_step6_1_native_probe.md`). All as hoped but two: a strip triangle drawn alone from an odd vertex has the opposite winding, and depth clipping can't be turned off, so `depthClipped` can't be found |
| 6.2 | ~~**Events and their values:** `PixelHistory` lists each event that touched the pixel, one modification each, with `preMod` and `postMod` colour (1x1 StretchRect) and depth and stencil (bisection at the pixel); Clear, ColorFill, the copies and GenerateMipSubLevels as `directShaderWrite`; `pixelHistory` on. A new `D3D9_Pixel_History` demo, modelled on `D3D11_Pixel_History` with the same markers where D3D9 can, which also records the target's pixel natively after each event~~ | Done, see "Pixel history" below (`d3d9_step6_2_events_values.md`). As on D3D11, Clear and ColorFill are modifications of their own rather than `directShaderWrite`, which only the copies and GenerateMipSubLevels are |
| 6.3 | ~~**Why fragments failed:** the occlusion query per test above, for every shader model and fixed function~~ | Done, see "Pixel history" below (`d3d9_step6_3_failures.md`). The queries turn the stages back on cumulatively, in pipeline order, rather than one test at a time. User clip planes are reported as `viewClipped`, which qrenderdoc now shows ("View clipped"). The sample mask only fails on multisampled targets: on single sampled ones it does nothing |
| 6.4 | ~~**Fragments within a draw:** the count, each fragment's `shaderOut` (colour and depth) and `postMod`, the `preMod`s chained, per fragment depth failures (`CheckDepthTestQuantised`) and discards, with blending~~ | Done, see "Pixel history" below (`d3d9_step6_4_fragments.md`). Not with stencil counting as planned: that replaces the draw's own stencil test and can't place discarded fragments. Instead each fragment's primitive is found by bisection (planned for 6.5), and the primitives up to it are drawn from the pixel as it was before the draw, put back exactly each time. So blending, depth and stencil within the draw are exact, and primitive IDs are reported |
| 6.5 | ~~**Primitive IDs and debugging:** the bisection is done (6.4); left are tests of each topology (fans, lines, points, point sprites), DrawIndexedPrimitiveUP and instancing with divisors, and `DebugPixel` honouring `DebugPixelInputs.primitive`~~ | Done, see "Debugging a fragment's primitive" under "Debugging pixel shaders" below (`d3d9_step6_5_debug_primitive.md`). Debugging a fragment with its primitive gives what the GPU's shader output for it, bit for bit, hidden by the depth test, failing the stencil test or rejected by the alpha test. Not ps_1_x: those can't be debugged at all until 5.9. The topologies' fragments are the GPU's |
| 6.6 | ~~**Formats and targets:** each render target format, mips and cube faces of render target textures, depth stencil formats as the target (D16, D24S8, D24X8, INTZ), multisampled targets (resolved values; `sub.sample` only through `sampleMasked`), sRGB writes~~ | Done, see "Pixel history" below (`d3d9_step6_6_formats_targets.md`). A8, L8 and L16 are read through system memory textures, which exist where their surfaces don't. Multisampled draws are split when they don't use the depth stencil, the pixel kept sample by sample with a 1x1 multisampled copy; a fragment's shader output is read at the pixel centre, and unknown when it doesn't cover it. ColorFill now records the level or face it fills, which pixel history needs (it listed a mip level's fill on level 0) |
| 6.7 | ~~**Finishing:** where it fits, the D3D9 test runs upstream's shared `rdtest.Pixel_History` checks (`util/test/rdtest/shared/Pixel_History.py`, used by D3D11, D3D12, GL and Vulkan) and a blend test like `D3D12_Blend_Pixel_History`; the docs (`docs/how/how_inspect_pixel.rst`), README, STATUS.md; UI screenshots; how long a busy pixel takes. Two things from 6.4 for the shared checks: its "300 Instances" draw is drawn once on D3D9 (the shader reads no instance data), and it expects a draw's fragments to have unknown stencil (-2), where D3D9 reports it~~ | Done, see "Pixel history" below (`d3d9_step6_7_finishing.md`). Upstream's shared checks pass on the two batches with their draws, with D3D9's differences declared in the test; a new `D3D9_Blend` demo and `D3D9_Blend_Pixel_History` test pass. They found two things, fixed: a draw that isn't split had its unknown shader output's depth and stencil 0 rather than -1, and past 255 fragments D3D9 listed the last primitive as the 255th, where the other APIs list the first 255 |

Order: 6.1 first; 6.2 before the rest; 6.3 and 6.4 in either order; 6.5 after 6.4.

#### What the GPU does for pixel history

Measured natively in 6.1 (`d3d9_step6_1_native_probe.md`) on the RTX 4070 Ti, and the decisions
they lead to:

- **Occlusion queries** scissored to one pixel count its fragments exactly, one per covering
  triangle, with colour writes off too. They follow the top-left rule, and leave out fragments
  that the alpha test, `texkill` or culling removes. Fixed function draws count the same way.
  - On multisampled targets they count samples: 4 for a covered pixel at 4x, 2 for half of one or
    under a `MULTISAMPLEMASK` of 0x5, and 4 with `MULTISAMPLEANTIALIAS` FALSE.
  - So the listing (6.2) and the failure tests (6.3) use them as D3D11 does.
- **Pixel values** come from a 1x1 StretchRect into a target of the same format and
  GetRenderTargetData.
  - Exact for every render target format on this GPU: 8, 10 and 16 bit, half and float, with NaN
    payloads, infinities, denormals and -0 kept. That includes mip levels and cube faces of
    render target textures, and StretchRect works inside a scene.
  - X bits come back 0 (X8R8G8B8, X1R5G5B5), so they're ignored.
  - A multisampled target's 1x1 StretchRect is that pixel's resolve, exactly.
  - A8, L8 and L16 render target textures have no system memory surface of their format to read
    into, so those need a draw that samples them into a float target instead, as pick pixel
    already does for textures it can't lock.
- **Clears and copies** are decided on the CPU, with no query:
  - Clear writes only inside the viewport, the scissor rect (when the scissor test is on) and its
    rects, for colour, depth and stencil alike. It ignores `COLORWRITEENABLE`.
  - ColorFill and StretchRect ignore the viewport and the scissor; only their rects count.
- **Parts of a draw** cover the same pixels with the same values, bit for bit, as in the whole
  draw. That was measured for every topology, indexed draws with a base vertex, the UP draws,
  lines, points and point sprites, and prefixes.
  - A fan's triangle p drawn as the list (0, p+1, p+2) is exact too.
  - A strip's odd triangle drawn alone from its first vertex has the opposite winding, so with
    culling it's culled wrongly; drawn as (p+1, p, p+2) it's exact. Prefixes start at vertex 0,
    so they keep every winding.
  - With instancing D3D9 draws instance by instance, and one instance drawn alone (stream 1's
    offset moved on, a count of 1) is exact.
  - Flat shading takes a list's and a strip's first vertex and a fan's second.
  - An instanced draw whose vertex shader reads nothing from the instance stream is drawn once:
    the demo's "300 Instances" (upstream's shared draw) leaves one fragment at its pixel, natively
    as at replay. With a shader that reads the instance data, every instance is drawn (measured in
    6.4). Since 6.7 the demo's draw reads its instance data, zeros, so it has the 300 fragments
    upstream's shared test expects.
- **Fragments within a draw.** Stencil INCR_SAT for pass, fail and depth fail (both faces) with
  EQUAL ref N picks the Nth fragment, in primitive order. That holds with both windings and on a
  4x target with `MULTISAMPLEANTIALIAS` FALSE.
  - The count stops at 255, after which the last fragment wins.
  - Fragments killed by `texkill` or the alpha test aren't counted. Fragments failing the depth
    test are, but write nothing.
  - So 6.4 counts twice, as D3D11 does: with a shader that doesn't discard and the alpha test
    off, and with the original shader.
- **Primitive IDs** (6.4) come from prefixes, which keep each triangle's winding: the fragment
  counts of primitives 0 to p-1 and 0 to p, or with instancing the instances before whole and the
  instance alone.
  - Debugging a chosen fragment (6.5) draws the primitives up to it, in its instance alone, with
    the depth, stencil and alpha tests off, so it's the last one drawn at the pixel: no primitive
    is drawn on its own either. Measured with the topologies' draws (6.5): fans, line lists and
    strips, point lists, point sprites, DrawIndexedPrimitiveUP and an instance divisor of 2 all
    draw in parts what they draw whole, and the fan's culled triangle and the lines and points
    away from the pixel add nothing there.
- **Depth clipping** can't be turned off: fragments outside the depth range aren't drawn, whatever
  `D3DRS_CLIPPING` says (with hardware vertex processing). So `depthClipped` is never set, and a
  draw whose fragments at the pixel are all clipped in depth isn't listed.
  - User clip planes clip vertex shader draws in clip space, `D3DRS_CLIPPING` FALSE or not, and
    not pretransformed vertices. The queries turn them off, and a test turns them back on (6.3).
- **sRGB writes** encode colour but not alpha. With blending, the target's stored value is used
  as it is, not decoded to linear: 0x80 plus 0.1 is stored as 0x80 / 255 + 0.1 encoded. Pixel
  history reads stored values and shader outputs as they are, so this needs no emulating.
- **Cost:** a waited for occlusion query takes 0.016 ms and a 1x1 readback 0.025 ms. A history's
  time goes on replaying up to each event.
- **Formats and targets** (6.6's probe, `d3d9_step6_6_formats_targets.md`):
  - Every render target format here blends (`D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING`), and all
    but A8 and X1R5G5B5 can be 4x multisampled.
  - A8, L8 and L16, which have no system memory surfaces, have system memory *textures*:
    GetRenderTargetData into one's level reads them exactly (256 of 256 values), and so does a
    1x1 StretchRect then GetRenderTargetData. So pixel history reads them like the others.
  - A multisampled pixel is kept by a 1x1 StretchRect into a 1x1 multisampled target of the same
    format and type, and put back the same way, sample by sample (A8R8G8B8, A16B16G16R16F,
    A32B32G32R32F: a per sample MIN afterwards resolves to what an untouched copy gives). A same
    sized multisampled copy can't be put back from with a rect (E_FAIL).
  - On a 4x target the pixel shader runs at the pixel centre, even when the fragment covers
    samples but not the centre, unless a sample mask moves it to a sample (as 5.10 found). With
    the centre covered, the output is the same as a single sampled target's there, bit for bit.
  - D16, D24S8 and D24X8 exist as surfaces and textures, and multisampled; INTZ isn't
    multisampled.

Not known yet:
- **How long a history takes** with many events: every step replays to the event, which the
  counters' partial replays help with.
- **Per sample values of multisampled targets,** which D3D9 can't read: step 5 found that masking
  to one sample moves the shading there. `sub.sample` only says whether `MULTISAMPLEMASK` let the
  sample through (6.6).
- **Other GPUs,** and **software vertex processing's** clipping.

## Automated tests

Upstream's `util/test/run_tests.py` runs every D3D9 demo, captures it, and checks the capture. With
`renderdoc.sln` and `util/test/demos.sln` built (Development x64):

```
powershell -File util\test\build_pymodule_py3.ps1
python util\test\run_tests_local.py -t "^D3D9|D3D11_D3DPERF"
```

- `build_pymodule_py3.ps1` builds the python module against the installed Python, since
  `run_tests.py` needs 3.7 or later and the build's own module is for qrenderdoc's bundled 3.6. It
  goes to `x64\Development\py3module\pymodules`, leaving the 3.6 one alone. Rebuild it when
  renderdoc's public API changes.
- `run_tests_local.py` runs `run_tests.py` with that module and `x64\Development`, and stops it from
  asking to register the Vulkan layer: on this machine an installed RenderDoc owns the registration,
  and changing it needs admin rights. Vulkan tests won't work through it; D3D9 and D3D11 ones don't
  need the layer. Other `run_tests.py` arguments pass through (`--artifacts`, `--temp`, `-j`...).
- Results go to `util\test\artifacts\output.log.html` unless `--artifacts` says otherwise.

The tests (`util/test/tests/D3D9`, and `tests/D3D11/D3D11_D3DPERF_Markers.py`) share
`rdtest/shared/D3D9_Test.py`, which:
- fails the test if the demo's log has a TEST_ERROR. Several demos check themselves (the wrapping
  checks, state left alone by reads during a capture, constants above c127 surviving Present), and
  only their log shows it.
- captures the demo itself rather than through `TestCase.get_capture()`, so that the demo runs for
  2 more seconds after the capture: some demos check things in the frames after a captured one,
  which the framework's capture would kill before they're logged. It doesn't support remote
  servers (`--remote`), unlike upstream's.
- runs the demo natively first where a test needs a reference from the GPU. The demos write their
  references to their tmp folder (`--tmp`), so they don't land in the source tree.
- runs the checks of the standalone scripts (`util/test/d3d9_*_check.py`), which each have a
  `check_capture(controller, ...)` function for this, with their output in the test log.

| Test | What it checks |
|---|---|
| `D3D9_Simple_Triangle` | The three triangles at replay, including the pixel shader constants one (96, 191, 0), SaveTexture's alpha, the pipeline state at every draw with constants read at length 0 (`d3d9_pipestate_check.py`), the constant blocks and FVF, replaying every action, and the structured export round trip (`check_export`) |
| `D3D9_Frame_Start_State` | The triangles, render states, and VS/PS float constants (c10, c20, c200, c180, and zero c138, c148) set before the first frame, the pipeline state check, the export round trip |
| `D3D9_Texture_Formats` | `d3d9_formats_check.py` against the native run's reference: each format's picked texels, each texture saved as a PNG, and the render target at replay. And that the reference written under RenderDoc is byte-identical to the native one |
| `D3D9_Mesh_Output` | `d3d9_mesh_check.py` against the native run's reference (a draw without a reference fails), and that the reference written under RenderDoc is byte-identical to the native one. The "vs_3_0 packed outputs" draw (11 semantics in 5 registers) is also checked against the GPU, read through a pixel shader that declares its inputs as the vertex shader declares its outputs, and its vertex shader output and pixel shader input signatures are checked. The "vs_3_0 texldl filtering" draw (a 2D, a cube, a volume and an sRGB vertex texture, with linear and point filters, mip filters, a LOD bias, MAXMIPLEVEL and each address mode) is checked against its C++ reference and against the GPU within 0.01, and has to be there |
| `D3D9_Overlay_Test` | `d3d9_overlay_check.py`, with the overlays saved in the test's tmp folder. Includes alpha tested, clipped and oDepth draws, whose Depth overlay has to be green exactly where the draw wrote |
| `D3D9_Resource_Contents` | Every object's contents at the start of the frame, as listed under "Checking `D3D9_Resource_Contents` captures": each level, face and slice texel by texel, the previous frame's colour in every region the frames alternate, the vertex and write-only index buffers, and each face and slice of the DXT1 cube and volume textures saved as a PNG. Then the triangle drawn from them |
| `D3D9_Dirty_Regions` | What UpdateTexture copies. The demo checks on the GPU, natively and under RenderDoc, that each frame's copies take exactly the dirty regions (in its log). The test checks at each of the frame's 7 UpdateTexture calls that the destination changed exactly in those regions, at each mip, cube face and volume slice: two rects of a 2D texture dirty when the frame starts, two rects on a cube face (copied as the box around them) and a whole face, two volume boxes, no rects, 6 rects, 7 rects (all of it), and a lock in the frame with D3DLOCK_NO_DIRTY_UPDATE beside one without. And the default pool textures' initial contents, from our shadow copies of what earlier frames copied |
| `D3D9_Capture_Edge_Cases` | The markers, and at the start of the frame: the automatic, multisampled (each sample), D16 and INTZ depth stencils texel by texel, the texture locked across Present, and the surface drawn with GDI. A D24S8 depth stencil cleared to 4096 depths before the frame (including 0.375 and 0.75000006, whose levels the formula before version 0x3 never wrote back), tested in the frame with ZFUNC EQUAL at the same depths: natively all pass (the demo checks), and at replay the draw's target has to be green everywhere. The first 8 values read have to be their depths' levels |
| `D3D9_Reset_Capture` | Both captures: frame 30's has only "After the reset" and a blue clear, the triggered one only "Frame" and a red clear |
| `D3D9_Wrapping_Check`, `D3D9Ex_Wrapping_Check` | The demo's own checks (in its log), and that the capture loads and replays |
| `D3D9_Counters` | The GPU duration and samples passed counters: each draw's samples passed against what the demo's own occlusion queries counted natively (2048, 0, 1024, 120000, 1, and 1024 for a 4x multisampled 16x16 square), a duration for every action, the full screen heavy draw's against the demo's own timestamps (within 4x either way), and that the replay is back at the event it was at afterwards |
| `D3D9_Resource_Usage` | Every texture, surface, buffer and constants pseudo buffer's usage against the exact list it should have: sampled and unsampled textures (a pixel sampler the shader doesn't read, a texture after a disabled fixed function stage), a vertex texture, used and unused streams, the index buffer only at the indexed draw, UP draws reading no buffers, both MRT targets, depth only with the depth test on, clears (both bound targets, as natively), StretchRect, a resolve, GetRenderTargetData, ColorFill, UpdateTexture, GenerateMipSubLevels and Unlock inside the frame |
| `D3D9_Failed_Calls` | Debug messages for failed calls. The 18 calls give the same results natively and under RenderDoc, and each of the 13 that fail natively has exactly one message, at its own event inside its marker, with the HRESULT as its ID. The event is named after the call ("(failed)") and its result is `D3DERR_INVALIDCALL`. Some parameters are checked: render target index 4, start register 300 or 224, a source rect 128 wide, a texture 0 wide. A failed lock records its texture, which is in the capture, and a failed call's constants aren't read. The 5 calls that succeed natively (3 Clears with targets of different sizes, one with a smaller depth stencil, and an UnlockRect without a lock) have no message, there are no other messages, they're returned only once, and the triangle drawn after the failed calls replays |
| `D3D9_Texture_LOD` | `SetLOD` on managed textures. The demo samples a 2D, a cube, a volume and a vertex texture at LODs 0 to 7 with a LOD set before the frame and MAXMIPLEVEL 0, then with a LOD set in the frame and MAXMIPLEVEL 1, and checks natively that the GPU read the levels expected (in its log). The test checks the same at replay, going to the second pass first so that the first has to undo the frame's SetLOD; the descriptors' first mip and mip count; VS Out of the vertex texture draw; the texture viewer showing mips 0, 3 and 6 of the 2D texture while its LOD is 4; and, opening the capture again with `D3D9_ForceReplayOnExDevice` set, that it replays on a D3D9Ex device with SetLOD ignored and the descriptors starting at mip 0, and that each of the 12 LODs it ignores (4 at the frame's start, 8 SetLOD calls) is a debug message naming the texture, the LOD and the setting |
| `D3D9_Custom_Shaders` | Custom display shaders. The demo samples each of its textures natively with a ps_3_0 shader and writes what the GPU returned; the test builds the same shader as a custom shader and checks its output against that at 6 texels of every subresource: a default pool 2D texture with 3 mips, a managed one (decoded on the CPU until step 8 moved replay to a plain D3D9 device, sampled directly since), L8 (sampled as L, L, L, 1), a cube and a volume texture with 2 mips, a render target surface, and a D24S8 depth stencil (depth and stencil from its clears). `SV_Position` and `TEXCOORD0` match the native draw. The prefix's values (`RD_TexDim`, the mip, slice, sample and type, the range) are checked for each texture, a global the prefix doesn't fill is 0, `Texture2D` and `SamplerState` sample like `sampler2D`, the UI's template builds, and a shader with an error or for ps_2_0 doesn't |
| `D3D9_Shader_Editing` | Shader editing. The demo draws nine quads with vs_1_1, vs_2_0 and vs_3_0, ps_1_1, ps_1_4, ps_2_0 and ps_3_0 shaders, bound when the frame starts, by a state block recorded before the frame, by `Set*Shader`, created during the frame, shared by two draws, and with fixed function pixel processing; natively it draws the scene with each of 10 edits in place of the original and writes what the GPU drew at 36 texels. The test builds each edit (HLSL, assembly or bytecode), replaces the original and checks the texels against the GPU's, checks the pipeline state (the original's ID, the edit's reflection) and, for vertex shaders, VS Out; then removes it and checks the original is back. An edit with a constant table keeps it, and the assembly edit, which has none, has the original's names. Every shader's disassembly assembles back to the same instructions, with no constant table, and replacing the original gives it the original's constants and samplers exactly (the 7 shaders with a table). Errors (HLSL, assembly, ps_1_x HLSL, a profile or bytecode of the other stage, bytecode with no end token, other stages) are reported, HLSL with no profile is shader model 3, a pixel shader doesn't replace a vertex shader, and freeing a replacement removes it |
| `D3D9_Shader_Debug_Zoo` | Vertex shader debugging. Each vertex of each instance of the vs_1_1 (hand assembled: `m4x4`, `a0` relative addressing, `expp`, `logp`, `lit`, `dst`, `frc`, comparisons, `oFog`, `oPts`), vs_2_0 (HLSL: a `loop` by `i0` over a relatively addressed array, a branch on `b0`, `sincos`, `pow`), vs_2_x (assembly: predicates, `setp`, `if_lt`, `break_gt`, a call), vs_3_0 (HLSL: a dynamic loop with a `break`, `texldl`) and instanced vs_3_0 (base vertex, start index, 2 instances) draws is debugged with `check_vertex_debug`: its outputs, through the trace's source variables, equal VS Out exactly, and `process_trace` steps the changes forwards and backwards consistently. Each step is on an instruction of the disassembly (not a declaration), registers are named and sized by register (`oFog` 1 column, `aL` an integer, `p0` booleans), the API says it can debug shaders, the fixed function draw says why it can't be debugged, and `DebugVertex` on the fixed function draw gives no debugger. The pipeline state's model for the vs_2_x shader is `vs_2_x`. Since 5.3 also a vs_2_x draw with nested calls (`rep` around `call l1`, which calls `l3`, then `callnz l2, b0`) and a vs_3_0 HLSL draw whose constant table has a row_major matrix, an array of structs, a matrix with two of its columns allocated and a bool array, and which makes an infinity (`1 / zero`). Every state's call stack ends with the label its instruction is in, and the call stacks each draw goes through are the expected ones; only `texldl` is flagged as a sample, and only the steps writing a NaN or infinity to a component they write (the names draw's `rcp` and the `mul` after it) are flagged as such. The names draw's constants are named, shaped and placed as the table allocates them (`texMat` as 4x2, nothing for `lights[2]`), each named register is also under "Registers", values read through them are the application's, and the compiler's literals are under "Literals" and nowhere else Since 5.7 also pixel shader debugging, with draws to two A32B32G32R32F targets of a ps_2_0 shader (arithmetic on colours and coordinates with constants), a ps_2_x one (`ps_2_a`: `ddx`, `ddy` and two targets) and a ps_3_0 one (vPos, vFace with a clockwise and a counter-clockwise triangle, a loop, a branch, derivatives, two targets and oDepth), each two triangles whose vertices have different w. The demo writes what the GPU wrote at 7 pixels of each (a whole quad, and others either side of the diagonal) natively; at each, the replay's pixels have to be those bit for bit, and the debugged pixel's `oC#` too, within 1e-6 relative for ps_2_0 and 1e-5 with derivatives, where the driver fuses a `mul` and an `add` (each difference is logged). `oDepth` has to match the D24S8 target to 24 bits, and `process_trace` has to step consistently. The ps_3_0 trace's vPos is the pixel, its vFace +1 or -1 by the triangle, `oC0`, `oC1`, `oDepth` (1 column) and `r0` are listed, and every step is on an instruction. A ps_1_1 draw says why it can't be debugged yet, and gives no debugger, as don't a pixel outside a draw and the fixed function draw's pixel. Since 5.8 also lookups and transcendentals, in 12 more draws (two more pairs of targets): `texld`, `texldp` and `texldb` of a trilinear mipmapped texture (ps_2_0), `texldd` with derivatives from `ddx`/`ddy` on an anisotropic sampler (ps_2_a), and in ps_3_0 a rotated anisotropic mapping, a cube and a volume texture with mips (`texldb`, `texldl`), a border colour with `texldl`, sRGB, a managed texture with `SetLOD(2)`, an 8x8 D24S8 shadow map drawn in the frame (`texldp` and `texldb`, compared and filtered), samplers with nothing bound, the 4x4 point sampled float texture, and transcendentals in HLSL and assembled. The debugger's outputs have to be the GPU's bit for bit at all 7 pixels of each, but the HLSL transcendentals' (1e-6, logged). The steps that sampled, and only those, are flagged as such, by instruction, and a trace stepped with the replay at another event still gives the GPU's outputs. A draw the GPU can't make (no D24S8 textures, no sRGB reads) is left out natively and skipped, with a line in the log. Since 5.10 also which fragment, in 8 more draws (two more pairs of targets, one whose first target is A8R8G8B8, one 4x multisampled with its own depth stencil): overlapping layers in one draw where depth writes with `texkill` (ps_3_0), `texkill` (ps_2_0), the alpha test (ps_2_a, with derivatives), stencil writes with `texkill` (ps_3_0) and the alpha test on the A8R8G8B8 target (whose oC0 is compared as it stores it) decide which is written, point sprites (ps_2_a), centroid inputs (ps_3_0), and depth layers on the multisampled target. The debugger's outputs have to be the GPU's bit for bit at all 7 pixels of each |
| `D3D9_Pixel_History` | Pixel history. The demo draws `D3D11_Pixel_History`'s batch (upstream's shared vertices and markers, where D3D9 has the feature) and then D3D9's own writes: a Clear with rects, one limited by the viewport and the scissor rect, ColorFill, StretchRect, UpdateSurface, a fixed function UP draw and an indexed draw with a base vertex, then draws made to fail D3D9's tests at one probe and pass at another: the alpha test (fixed function and ps_3_0), texkill (ps_1_1 and ps_2_0), two-sided stencil, a user clip plane, and sample masks of 0 and 0x5, then draws with several fragments at a probe: blended layers, stencil layers that fail, pass and fail as the draw's own fragments change the stencil, texkill, fixed function and ps_3_0 alpha test layers, a strip folded so that its odd triangle 3 covers the probe, 4 instanced layers, 300 instances, and the topologies (6.5): a fan folded back with its middle triangle culled, a line list and a line strip with lines crossing the probe and lines not, a point list, point sprites of 6 pixels, blended DrawIndexedPrimitiveUP layers, and 6 instances with an instance divisor of 2. Those go into an A8R8G8B8 target with an INTZ depth stencil, then into one with no depth stencil, then (the clear, the failure tests and the fragment draws that need no depth stencil) into a 4x multisampled one. Natively its third frame records the probe pixels before each batch and after every event: the colour (resolved when multisampled), the depth (INTZ sampled) and stencil (stencil tests), and for each draw the samples it leaves at the probe with the pipeline's stages turned on one after another (occlusion queries, as pixel history makes), and its fragments there: each one's primitive (the draw's first n primitives drawn), whether the shader kept it, its shader output (a float target and a scratch INTZ depth stencil), with the alpha test its output with the alpha test off too, and, when there are several, the pixel after it (the batch repeated from its start and the primitives up to it drawn, inside an occlusion query). The test checks every probe's history of the colour target of each batch and of the depth stencil, at the batch's last event: the events listed are exactly the draws the native queries found (for the depth stencil, those with the depth or stencil test on) and the clears and copies whose rectangles hold the probe; each one's colour before and after is the GPU's bit for bit, its depth within 1e-7 and its stencil exactly; each draw's failure flags are exactly the first stage that left nothing natively, and none for clears and copies; a draw with fragments natively is exactly those fragments, each with the native primitive, failure (discarded, depth, stencil), shader output bit for bit (none when discarded) and pixel after it, chained to the next's before; copies and only copies are direct writes; a colour target's clears and copies and the batches without a depth stencil have no depth (-1), the depth stencil's modifications no colour. A table in the test says how each failing draw is made to fail at its probes, per batch, and another which fragments each draw with several has (primitive and result), and the native run has to agree. At "Simple Test" only the events up to it are listed. Then (6.5) each colour target draw with several fragments at a probe, and the designed ones, is debugged at the probe with each primitive (`DebugPixelInputs.primitive`, the last fragment with it): the debugged oC0 has to be the shader's native output for that fragment with the alpha test off, within 1e-6 relative (all bit for bit so far); fragments `texkill` discarded have to debug, with nothing to compare; and the fan's culled primitive and primitive 99 have to debug as no primitive does. Since 6.6 there are 25 batches: besides those three, one per other render target format (X8R8G8B8, R5G6B5, X1R5G5B5, A2R10G10B10, A2B10G10R10, A16B16G16R16, G16R16, R16F, G16R16F, A16B16G16R16F, R32F, G32R32F, A32B32G32R32F, A8, L8, L16), mip level 1 of a texture twice the size, the -Y face of a cube, and sRGB writes, each with the clear, blended, texkill, instanced, partly covering and alpha tested layers and a Clear with rects, the mip level and the cube face also with ColorFill, StretchRect and UpdateSurface into them and a Clear and ColorFill of the texture's other level or face, which mustn't be listed; and one per depth stencil format (D16, D24S8, D24X8 surfaces), with the draws that use it. The multisampled batch now has the fragment draws too, with a layer covering two of the probe's samples but not its centre. Natively the probes' colour is recorded as the stored bytes (read through a system memory texture of the format, which A8, L8 and L16 have), decoded by the test as RenderDoc decodes them, and depth stencils that can't be sampled are read with the depth test, bit by bit, checked natively against sampling the INTZ one at every probe. The test also checks that a fragment's shader output on the multisampled target is unknown when natively its primitive doesn't cover the pixel centre, and that choosing samples 0 to 3 at 'Sample Mask 5' (0x5) marks 1 and 3 masked with the resolved values. 56 probes, 906 events. `APIProperties.pixelHistory` is on. Since 6.7 it also runs upstream's shared pixel history checks (`rdtest.Pixel_History`) on the Basic and Colour Only batches, with D3D9's differences taken out of what they expect (no `unboundPS`, no depth clipping, no "No Output Shader", and the stencil between a draw's fragments known and chained rather than unknown); "300 Instances" reads its instance data, so it has 300 fragments, and "Sample Colouring" is drawn in sample 0's colour |
| `D3D9_Blend_Pixel_History` | Pixel history of a busy pixel (6.7): upstream's `D3D12_Blend_Pixel_History` on `D3D9_Blend`, a port of `D3D12_Blend`. A triangle with colour 1/255 is drawn into an A32B32G32R32F target with additive blending: 31 red ones in draws of 1, 2, 4, 8 and 16, 255 green in one draw, 512 blue in one, then after a clear all 783 in one. At the pixel they cover, each fragment's primitive, shader output and value after it, within a 256th; 255 fragments for the draws with more, the last with the draw's value; each value before is the one before's after. It also logs how long the history took, and checks its last value against the replay's |
| `D3D11_D3DPERF_Markers` | `d3d11_d3dperf_check.py`: the markers nest as drawn, with their colours |

What they don't cover:
- The UI. Anything that shows in qrenderdoc still needs checking there by hand, with screenshots.
- Comparing the D3D9 disassembly with fxc's: there's no fxc in the tests. The unit tests
  (`renderdoccmd test unit "[d3d9]"`) cover the parser and disassembler.
- `GetFrontBufferData`'s surface (it holds whatever was on the screen) and the recorded state
  block's contents, which were checked in the XML export.

First run (`d3d9_automated_tests.md`): all 11 passed in under a minute. Upstream's D3D11 tests,
run to check the framework change, passed apart from `D3D11_Shader_ISA`, which needs AMD's driver
(`atidxx64.dll`) for its AMDIL target and can't pass on this NVIDIA machine.

`--x86` runs the same tests on the 32-bit demos, with `renderdoc.sln` and `demos.sln` also built for
x86 (see "32-bit programs"):

```
python util\test\run_tests_local.py --x86 -t "^D3D9|D3D11_D3DPERF"
```

`D3D9_Test` checks that each capture's recorded machine (`RecordedMachineIdent`) has the bitness of
the demos binary it ran, from the binary's PE header.

## 32-bit programs

32-bit D3D9 programs are captured by the x86 build and replayed by the x64 one, as upstream does for
D3D11:
- The x64 build can't inject into a 32-bit process. `win32_process.cpp` hands the launch to the
  32-bit `renderdoccmd.exe`, which injects the 32-bit `renderdoc.dll`.
- A development build finds that in `Win32\<config>` next to `x64\<config>`; an installed one has
  it in `x86\`. So testing 32-bit programs needs `renderdoc.sln` built for both.
- Captures have the same format from both: window handles are serialised as 64-bit values, and
  nothing serialised is pointer-sized.

Tested in `d3d9_x86.md`:
- **Builds:** `renderdoc.sln` builds for x86 with 0 warnings.
- **Unit tests:** the `[d3d9]` tests pass as 32-bit code, with the same counts as x64.
- **Automated tests:** all 11 pass against the 32-bit demos (`--x86`), each capture recorded as
  `Windows x86 32-bit`.
- **UI:** the x64 qrenderdoc launches, captures and opens a 32-bit demo, with the texture viewer,
  pipeline state and mesh viewer correct.

Nothing in the driver needed changing.

The 32-bit demos leave out upstream's Vulkan and D3D12 demos (`demos.vcxproj`), which no longer
compile for 32-bit.

Native references from the two architectures:
- **`D3D9_Texture_Formats`:** identical.
- **`D3D9_Mesh_Output`:** a few vertex shader colour outputs differ by 1/255. Those references come
  from `ProcessVertices`, which runs on the CPU in the 32-bit or 64-bit `d3d9.dll`, and the two
  round differently. Each run is checked against its own reference.

Not tested:
- **A real 32-bit game near its address space limit:** see the memory item under "Needs testing"
  and step 2b.
- **32-bit replay:** the x86 qrenderdoc.
- **Global process hooking.**

## GPU counters

`d3d9_counters.cpp` gives the event browser's Duration column and the performance counter viewer
two counters, `EventGPUDuration` and `SamplesPassed`, under "D3D9 Built-in":
- **How:** as on D3D11. For each action that isn't a marker, the frame is replayed up to it without
  it, then the action alone is replayed between two `D3DQUERYTYPE_TIMESTAMP` queries and inside a
  `D3DQUERYTYPE_OCCLUSION` query. One `TIMESTAMPDISJOINT` and one `TIMESTAMPFREQ` query cover the
  whole fetch. The queries are made on the real device, so they aren't resources of the capture.
- **Which actions:** every one that isn't a marker, so clears, copies and Present get a duration
  too. Each partial replay ends the scene it started, so the second timestamp comes after the
  action's `EndScene`.
- **Afterwards** the frame is replayed to the event the replay controller was last at. D3D9's
  texture viewer and pixel picking read the live device, so they'd otherwise show the end of the
  frame.
- **Which counters:** a counter is only offered if the GPU supports its queries (checked once with
  `CreateQuery(type, NULL)`). D3D9 has no pipeline statistics query: `VERTEXSTATS`, `PIPELINETIMINGS`
  and the other timing queries are optional, and aren't offered. NVIDIA's driver 32.0.16.1088
  supports none of them, 32-bit or 64-bit (checked with `CreateQuery(type, NULL)` natively).
- **Failures** give -1 for a duration and `0xFFFFFFFFFFFFFFFF` for a sample count, as on D3D11. A
  query that doesn't answer within about 10 seconds (a lost device) counts as failed.

Limitations:
- **Durations depend on the GPU's clocks when they're fetched.** A fetch is too little work to raise
  them, so with an idle GPU every duration comes out several times longer. On the RTX 4070 Ti the
  heavy draw of `D3D9_Counters` takes 0.84-0.88 ms at 2835 MHz (P0, the GPU busy with something else) and
  4.5-11.9 ms with the GPU idle at 210 MHz (P8), in qrenderdoc and from Python alike. Natively it
  takes 0.91-0.97 ms. D3D11's counters are measured the same way.
- **Resolution:** NVIDIA's timestamp frequency is 100 MHz, but its timestamps step in about 1 µs,
  so short draws read 0 or about 1 µs.

Tested in `d3d9_step3.md`: `D3D9_Counters` passes on x64 and x86, with the app's own occlusion and
timestamp queries nested around RenderDoc's at replay. In qrenderdoc the event browser's Duration
column and the performance counter viewer show both counters.

## Resource usage

`GetUsage` lists, for each texture, surface and buffer, the events that use it and how. It drives
the Resource Inspector's "Usage in Frame" list, the timeline's usage markers for the texture being
viewed, and later pixel history. It's recorded while the capture loads, as on D3D11, from the
state the device has at each event (`d3d9_pipestate.cpp`, "Resource usage"):

| Event | Usage |
|---|---|
| Draws | `VertexBuffer` for the streams the vertex declaration reads (not other bound streams), `IndexBuffer` for indexed draws, `VS_Resource`/`PS_Resource` for the textures each stage samples, `VS_Constants`/`PS_Constants` on the constants pseudo buffers, `ColorTarget` for each bound render target, `DepthStencilTarget` when the depth or stencil test is on |
| `DrawPrimitiveUP`, `DrawIndexedPrimitiveUP` | as draws, but no vertex or index buffers: they read the application's memory |
| `DrawRectPatch`, `DrawTriPatch` | as draws, without an index buffer |
| `ProcessVertices` | the streams, the vertex shader's textures and constants, and `StreamOut` for the destination buffer |
| `Clear` | `Clear` on every bound render target for a colour clear, and on the depth stencil for a depth or stencil clear |
| `ColorFill` | `Clear` |
| `StretchRect`, `UpdateSurface`, `UpdateTexture`, `GetRenderTargetData` | `CopySrc` and `CopyDst`, or `Copy` within one texture. A `StretchRect` from a multisampled surface is `ResolveSrc` and `ResolveDst` |
| `GenerateMipSubLevels` | `GenMips` |
| `Unlock` inside the frame, GDI drawing (`ReleaseDC`), `GetFrontBufferData` | `CPUWrite` |

Decisions:
- **Which textures a stage samples** comes from `GetDescriptorAccess`, so with reflection only the
  samplers a shader declares count, and without a pixel shader the texture stages up to the first
  disabled one. A texture bound to an unused sampler isn't listed.
- **Surfaces** are listed under the texture that owns them, as the texture viewer shows them.
- **Render targets** count as written whatever `COLORWRITEENABLE` says, as on D3D11. The depth
  stencil only counts when `ZENABLE` or `STENCILENABLE` is on, since D3D9 programs often leave one
  bound with the tests off.
- **A colour Clear clears every bound render target.** `D3D9_Resource_Usage` checks that natively
  first: with two targets bound, both turn the clear colour. (While writing that demo, a Clear with
  targets of different sizes seemed to fail. `D3D9_Failed_Calls` found that it succeeds natively
  with either target the wider one, with a taller second target (64x36 and 64x32, the sizes that
  seemed to fail), and with a depth stencil smaller than the target. So that failure had another
  cause, which wasn't tracked down.)
- **The constants pseudo buffers** are created after loading, so their uses are kept by index and
  added then.

Tested in `d3d9_step3.md`: `D3D9_Resource_Usage` passes on x64 and x86, and in qrenderdoc the
Resource Inspector and the timeline show the uses.

Not covered: `ProcessVertices`, the patch draws, `UpdateSurface`, GDI drawing and
`GetFrontBufferData` aren't in the test; they share the code paths of the calls that are.

## Debug messages

D3D9's debug runtime doesn't run on Windows 8 and later, so there are no API messages to collect.
What the runtime does do is reject some invalid calls with an error, and those are reported
instead.

A call that fails while capturing is recorded into the frame as a `FailedCall` chunk
(`RecordFailedCall` in `d3d9_device.h`). On replay:
- it's an event named after the call, such as `IDirect3DDevice9::StretchRect (failed)`, with the
  call's name, its result (`D3DERR_INVALIDCALL` and so on) and its parameters;
- the Errors and Warnings window has a message at that event: "IDirect3DDevice9::StretchRect
  returned D3DERR_INVALIDCALL (0x8876086C) when it was captured, so it isn't replayed." The source
  is API, the severity High, the ID the HRESULT, and the category comes from the call (state
  setting, execution, resource manipulation or state creation, as D3D11's debug layer has them).

This covers every device call recorded into the frame, creations made mid-frame, locks and
unlocks, `IDirect3DQuery9::Issue` and state block `Capture` and `Apply`.

Decisions:
- **The call isn't replayed.** A D3D9 call that fails doesn't do anything.
- **Parameters** are written by the call's own `Serialise_` function, after the name and result.
  On replay that function reads them back with the state set so that it doesn't replay anything
  (`ReadFailedCallParameters`).
- **Arrays sized by the call's own counts aren't read:** shader constants, UP draws' vertex and
  index data, `Clear`'s rects and the convolution kernel. The runtime may have rejected the call
  because a count was wrong, and reading that much of the application's memory could crash. Their
  counts are still there.
- **Name and result only** for shader creation (the bytecode might not parse), state block
  creation, `EndStateBlock` and `CreateAdditionalSwapChain`.
- **Calls on objects** (locks, unlocks, `Issue`, `Capture`, `Apply`) record the object, and add it
  to the capture so it shows by name. Resources in a failed device call's parameters aren't added:
  one that only failed calls use shows as "Unknown Resource".
- **A call that fails on replay**, having succeeded when captured, gets a message too while the
  capture loads ("... on replay, though it succeeded when captured.", source RuntimeWarning).
- **Messages are returned once**, as on D3D11.
- **`Present`** isn't covered: it ends the frame before the real call is made.

What the runtime doesn't check, natively on the test machine, so these give no message:
- `SetTexture(300, ...)`, `SetSamplerState(300, ...)`, `SetRenderState((D3DRENDERSTATETYPE)1000,
  ...)` and `SetStreamSource(16, ...)` return S_OK. The first native run of the demo, which made
  them, ended with heap corruption (0xC0000374), so the demo doesn't make them now. Which call
  caused it wasn't narrowed down.
- An unaligned stream offset, and `Issue(D3DISSUE_BEGIN)` on an event query, return S_OK.
- `DrawIndexedPrimitive` without an index buffer fails on the first frame and returns S_OK from
  the second on. `D3D9_Failed_Calls` warns if any call's result changes between frames, since the
  capture is of a later frame than the one whose results it writes.
- `UnlockRect` on a texture that isn't locked returns S_OK.

Tested in `d3d9_step3.md`: `D3D9_Failed_Calls` passes on x64 and x86, and qrenderdoc shows the
messages, the failed calls' parameters, and a failed lock's texture by name.

Not covered: no call in the tests fails on replay only, so those messages are untested. Failed
creations other than `CreateTexture`, failed calls on objects other than `LockRect`, and failed
draws aren't in the test either; the draws because no draw failed reliably natively.

## Custom display shaders

The texture viewer's custom shaders (`d3d9_customshader.cpp`), as on D3D11: the user's pixel shader
is drawn over the viewed subresource into a texture of RenderDoc's own, which the texture viewer
shows, picks and saves instead. That texture is A16B16G16R16F with the viewed texture's size and
mips, created through the wrapped device like the overlay texture so that it has a ResourceId.

D3D9 has no texture objects, constant buffers or integer loads, so D3D9's custom shaders are HLSL
compiled as ps_3_0 (or ps_3_0 bytecode), with their own prefix (`GetCustomShaderSourcePrefixes`):
- **The texture is in a sampler.** It's the texture the texture viewer itself samples
  (`GetDisplaySource`): the application's texture where that can be sampled directly, a copy of a
  render target surface, or the subresource decoded on the CPU into a 2D A32B32G32R32F texture.
  RenderDoc binds it to every sampler the shader declares with the matching type (`sampler2D` for
  2D data, `samplerCUBE` for a cube texture, `sampler3D` for a volume), read from the bytecode's
  `dcl` instructions, with point filtering and clamping. The prefix names `s0`, `s1` and `s2`
  (`RD_FLOAT_2D_BINDING` and so on), but HLSL's `Texture2D` and `SamplerState` pairs work too,
  though fxc gives them a sampler register of its own.
- **`RD_TextureType()` says which sampler holds the data**, not the texture's type: 2D, 3D or Cube,
  or Depth and DepthStencil for depth stencils, which are decoded to 2D with depth in red and
  stencil in green. A cube face or volume slice that has to be decoded is 2D.
- **The `RD_` functions read float4 constants** that the compiler places, found by name in the
  shader's constant table. Every other constant is 0, as D3D11 leaves the `$Globals` it doesn't
  recognise. ps_3_0 only converts a float it knows is positive to `uint`, so the prefix's
  functions use `max(x, 0)` first.
- **The vertex shader is the texture viewer's**, which now writes all of `TEXCOORD0` (z and w 0).
  `SV_Position` is `VPOS` on ps_3_0, which has pixel centres at integer coordinates, where D3D11's
  are at .5.
- **`RD_SelectedSample()`** is -samples for a multisampled render target, which is resolved, and
  the selected sample for a multisampled depth stencil (the first for "average").
- **YUY2 and UYVY** are decoded to (V, Y, U) at full rate, so `RD_YUVDownsampleRate()` is (1, 1, 1,
  8) and `RD_YUVAChannels()` (1, 2, 0, 255) for them, and 0 for other formats.
- **The prefix ends with `#line 1`**, so compile errors give the line in the user's file.
- **The older `RENDERDOC_` globals** that D3D11 fills by name aren't supported.

The sampled values are what a D3D9 shader gets, not what the texture viewer shows: L8 samples as
(L, L, L, 1) where the texture viewer shows (L, 0, 0, 1), and sRGB isn't decoded
(`D3DSAMP_SRGBTEXTURE` is off). Decoded textures have the values the texture viewer shows.

qrenderdoc's shader editor inserts D3D9 snippets (constants, samplers, resources) for D3D9
captures, and `docs/how/how_custom_visualisation.rst` has a D3D9 section.

Tested in `d3d9_step3.md`: `D3D9_Custom_Shaders` passes, and in qrenderdoc a custom shader shows a
texture's alpha and a depth stencil's stencil, and the editor inserts the D3D9 snippets.

Not covered: multisampled textures, YUV formats and textures decoded because of their format (P8,
ATI1 and so on) aren't in the test; they go through the same decoded path as the depth stencil
(and the managed texture, until step 8 moved replay to a plain D3D9 device, where it's sampled
directly).

## Shader editing

Editing a shader from the pipeline state, as on D3D11 (`d3d9_shaderedit.cpp`): `BuildTargetShader`
creates a shader through the wrapped device, so it has a ResourceId, and `ReplaceResource` has the
resource manager return it in place of the original. Every way a shader gets bound on replay looks
it up by ID there: replayed `Set*Shader` calls, the bindings in `BeginCaptureFrame`, and state
blocks' initial contents (`ApplyStateBlockContents`). State blocks created or captured during the
frame record what replay bound, which is the replacement. Nothing else in the replay needed
changing for it.

- **What can be built** (`GetTargetShaderEncodings`, `BuildShaderBytecode`):
  - HLSL, compiled by d3dcompiler_47 for the profile given with `/T`, or vs_3_0 / ps_3_0 without
    one. It compiles vs_1_1 to vs_3_0 and ps_2_0 to ps_3_0. It doesn't compile ps_1_x (error
    X3539).
  - D3D9 assembly, a new encoding (`ShaderEncoding::D3D9Asm`), assembled by d3dcompiler_47's
    `D3DAssemble`, which takes every model, ps_1_x included. It isn't declared in d3dcompiler.h, but
    d3dcompiler_47 exports it; the signature is Wine's.
  - D3D9 bytecode, as given.
  - Whatever is built has to parse completely with a version token of the right stage, since the
    runtime reads bytecode up to its end token with no length. Other stages are an error.
- **The pipeline state** reports the original's ID with the replacement's reflection, as D3D11
  does, so the shader viewer and the constants show the edited shader's registers.
- **Mesh output** runs the replacement's bytecode, since it looks the bound shader up by its ID;
  the cache is cleared when a replacement is added or removed.
- **A shader only replaces a shader of the same stage.** `ReplaceResource` ignores anything else
  (with a warning), since the replacement is bound with the original's `Set*Shader`.
- **`FreeTargetResource`** removes the replacement first, and then only releases the shader after
  the next replay. Releasing it straight away, after a replay that drew with it, made NVIDIA's
  driver read freed memory in the next replay's first draw (see `d3d9_step4.md`); the cause inside
  the driver wasn't found. The reflection is kept, the replay controller may still point to it.
- Custom display shaders build through `BuildShaderBytecode` too.
- **Edits keep the original's constant table** (`d3d9_edit_ctab.md`). An edit assembled from the
  disassembly has none, since in the disassembly the table is only comments, so its constants
  and samplers were named by register (`c0`, `s0`). `ReplaceResource` now gives a replacement
  without a table the original's: the edit's reflection and disassembly are read again with the
  original's `CTAB` comment put after its version token, so the pipeline state, the constants and
  the shader viewer show the original's names. Only for shaders built by `BuildTargetShader`, and
  not for an edit with a table of its own (HLSL, or bytecode with one), which keeps it. The device
  still runs the edit as built; comments don't change what a shader does. The names go by
  register, so a register the edit uses for something else is still shown with the original's
  name, as the comment at the top of the edited disassembly says.

In qrenderdoc the D3D9 pipeline state has an Edit button for each shader, with:
- **Edit Disassembly**, the default: the shader's disassembly as D3D9 assembly. It's in fxc's
  format, so it assembles back to the same instructions. Comments aren't kept, so the assembled
  shader has no constant table, and `ReplaceResource` gives it the original's (see "Edits keep
  the original's constant table" above).
- **Edit Generated Stub**: HLSL from the reflection (`PipelineStateViewer::GenerateD3D9HLSLStub`):
  the constants and samplers at the registers the shader used, structs named after their variable
  (D3D9 constant tables have no struct names), `row_major` matrices, and input and output structs
  with D3D9 semantics. The compile options have `/T` with the shader's own model from its version
  token, since vs_3_0 and ps_3_0 only work with each other; ps_1_x becomes ps_2_0 and 2_x becomes
  2_a. Constants named by register can be literals the shader defines, which the stub can't tell
  from registers it reads.

The shader editor highlights D3D9 assembly like HLSL (its comments are `//`), says it can't
insert snippets into it, and saves it as `.asm`. `docs/how/how_edit_shader.rst` has a D3D9
section.

Tested in `d3d9_step4.md`: `D3D9_Shader_Editing` passes on x64 and x86, and in qrenderdoc an edited
ps_1_1 disassembly is applied and drawn, and the stub compiles unchanged for each of the demo's
shader models.

Not covered: shaders from real games, which may have no constant table or come from other
compilers; predicates and the rarer instructions in the assembly round trip (every shader in the D3D9
tests' captures assembles back the same, `D3D9_Mesh_Output`'s loops, relative addressing and
`texldl` included, but none uses predicates); structs and
matrices in the stub (the demo's shaders have none); software vertex processing shaders (vs_2_sw,
vs_3_sw), which `/T` takes but nothing tested.

## Needs testing

- **Reset / ResetEx with real games.** `D3D9_Wrapping_Check` and `D3D9Ex_Wrapping_Check` exercise
  Reset in a controlled way, but it hasn't been tested with a real game yet. Things to try: alt-tab
  out of and back into fullscreen, changing resolution, games that recreate D3DPOOL_DEFAULT
  resources on device loss. Watch for Reset failing only under RenderDoc (something of ours holding a
  D3DPOOL_DEFAULT reference), and for crashes after Reset (stale back buffer or depth stencil
  wrappers).
- The D3DPERF marker hooks moved to the D3D11 project upstream. They now share `d3d9.dll` with our
  device creation hooks. `D3D11_D3DPERF_Markers` draws inside D3DPERF regions and a marker, with no
  D3D9 device, and `util/test/d3d11_d3dperf_check.py capture.rdc` checks the capture's action tree.
  Tested in `d3d9_formats_d3dperf_test.md`: the markers nest as drawn and keep their colours, and
  upstream's `D3D11_Refcount_Check` passes under RenderDoc. The D3DPERF functions return different
  values under RenderDoc (BeginEvent 0 where native returns -1); that's upstream's D3D11 hook, and
  the refcount test doesn't depend on it.
- Toggling the overlay in a real game shouldn't change anything in the scene. The overlay saves and
  restores only the state it changes; that's tested with `D3D9_Frame_Start_State` and the wrapping
  checks, but not yet in a game.
- Device loss during a capture: the capture is discarded and retried when the device works again.
  Only tested by reading the code, losing a device on purpose needs a real fullscreen game.
- Applications' own `D3DSBT_ALL` state blocks have the same constant-copying behaviour natively:
  `CreateStateBlock(D3DSBT_ALL)` stores copies of c0-c127 as c128-c255 (with hardware and pure
  vertex processing), while one refilled with `Capture()` holds the right values. We pass them
  through as they are; replay (phase 3) creates them the same way, and the creation's values are
  replaced by the initial contents anyway.
- Sampler 256 (`D3DDMAPSAMPLER`) reads back `ADDRESSU` 0xBAADCAFE natively. It's recorded as read.
- Capture time and memory use with resource contents in a real game. Contents are read during the
  captured frame, and the shadow copies (below) cost memory in 32-bit games. Capturing 32-bit
  programs works (`d3d9_x86.md`), but only with the demos, which use little memory.

## Known gaps in resource contents

- Depth stencils that can't be locked are read with the depth and stencil tests
  (`d3d9_depth.cpp`): a bisection per depth bit with `oDepth` and ZFUNC LESSEQUAL, and a test per
  stencil bit with STENCILFUNC EQUAL. Multisampled ones are read a sample at a time with
  D3DRS_MULTISAMPLEMASK and stored with one slice per sample. What's left:
  - D24FS8 (its depth is a 20e4 float) and D3DMULTISAMPLE_NONMASKABLE still can't be read, and
    keep a note saying so. D32 is read to 24 bits.
  - It needs shader model 3 and d3dcompiler_47.dll, which RenderDoc ships.
  - What's stored is the integer l whose depth, computed in the shader as
    `(l + (l >= 2^(n-1) ? 1 : 0)) * 2^-n` for n depth bits, the GPU rounds to the stored level.
    Replay writes it back with exactly that formula. fp32 computes it exactly, and on an RTX 4070
    Ti, which rounds fragment depths to the format's levels before comparing and stores Clear's
    value as one of the levels too, it lands on each of D24's 2^24 levels and D16's 2^16 exactly
    once, in order. So l is the level's index, every level is written back, and the texture viewer
    shows the level's value. A probe tested every level and 16.7 million drawn and 65,536 cleared
    depths for D24S8, D24X8 and INTZ, and D16: each read back and written again landed on its
    level (`d3d9_step8_d24_levels.md`). The GPU converts a depth d to the level nearest
    `d * (2^n - 1)`, near enough (not exactly: 0.24% of random depths land next to that), and
    `l * 2^-n` lands on `l - l * 2^-n`, which rounds to l - 1 above half way, hence the 1 added.
  - (Fixed in step 8.) Until capture version 0x3 the formula was `l * fp32(1 / max)`. fp32
    `1 / max` rounds up, so for D24 it never reached two levels, 0x600000 (a depth of 0.375) and
    0xC00000 (0.75000006), which came back one level lower, and its l was one below the level's
    index for 37.5% of D24's levels. For D16 it gives the same integers as the new formula. Older
    captures hold those integers, so replay writes them back with the old formula
    (`DepthFormula` in `d3d9_depth.cpp`); a version 0x2 capture replayed the same as with the old
    driver. Retested in `d3d9_step8_d24_levels.md`: passed. D16 cleared to 0.5 reads 0x7FFF, its
    level, as before (the GPU rounds that tie down). There's no lockable D16 or D24 on that GPU
    (D16_LOCKABLE fails), so the bits stored can't be checked directly, and D15S1, D24X4S4 and
    D32 aren't supported on it, so the formula is untested for them.
  - Reading needs multisampled R32F render targets for multisampled depth stencils.
  - Replay writes them back with `oDepth` and ZFUNC ALWAYS, and the stencil with a draw per bit
    using REPLACE and a write mask of that bit (`WriteDepthStencil`, phase 3a).
  - Not considered: creating the application's depth stencils as INTZ textures behind its back. D16
    would become 24-bit, it can't be multisampled, and it changes behaviour even without a capture.
- State blocks are read by applying them to the real device, reading the whole device state back
  and setting back whatever changed, so their initial contents are a full device state. Which
  states a state block covers comes from its creation: the type for CreateStateBlock, and the calls
  between BeginStateBlock and EndStateBlock, which are kept with its creation chunk even when they
  happen outside a capture. A state block (or depth stencil) that has to be read while the
  application is recording a state block gets a note instead, since our calls would be recorded.
- D3DPOOL_DEFAULT textures without RENDERTARGET, DEPTHSTENCIL or DYNAMIC usage can't be locked or
  copied from, so we keep a copy of what UpdateTexture and UpdateSurface upload to them (the shadow).
  That costs as much memory as the textures themselves, all the time, which matters for 32-bit
  games. Formats whose layout we don't know get no shadow.
- D3DUSAGE_WRITEONLY buffers are read back by locking them read-only, which works on current
  drivers but is slow, and isn't guaranteed to return the data.
- GDI drawing is recorded as the whole surface after ReleaseDC, and GetFrontBufferData as the
  whole destination surface, since replay can't redo either.
- A lock taken before the capture and released during it is recorded at its Unlock. The object's
  initial contents are read after the Unlock (they can't be read while it's locked), which is fine
  because the Unlock chunk then writes the same data again. An object still locked when the frame
  ends can't be read and gets a note.
- The back buffer's initial contents include the overlay text, since the overlay is drawn into
  the back buffer before the Present the capture starts at.
- UpdateTexture copies the source's dirty region: see "Dirty regions" below.

### Dirty regions

UpdateTexture copies only the part of the source the runtime considers dirty, then clears it. That
part grows with locks of level 0 (without D3DLOCK_NO_DIRTY_UPDATE), including locks through the
level's surface, and with AddDirtyRect and AddDirtyBox; a new texture is entirely dirty. Texture
streaming relies on it. We track it for every texture (`D3D9DirtyRegion` in `d3d9_contents.h`):
- for the shadow copies of D3DPOOL_DEFAULT textures, which take what UpdateTexture copies;
- in captures, from version 0x2 (step 8; 0x3 changed how depth stencils are stored, see "Known
  gaps in resource contents"): the initial contents of a D3DPOOL_SYSTEMMEM texture,
  which is the only kind UpdateTexture copies from, hold its dirty region as the frame started.
  Anything that changes the region during the frame (a lock, AddDirtyRect, UpdateTexture from it)
  reads the initial contents first, so they have the region before the change.

At replay, after writing a system memory texture's initial contents (which makes it all dirty),
`SetDirtyRegions` clears the region with an UpdateTexture into a scratch D3DPOOL_DEFAULT texture
holding just the smallest level, then adds the captured boxes back with AddDirtyRect and
AddDirtyBox. A texture whose captured region is all of it skips the clear. Locks in the frame that
had D3DLOCK_NO_DIRTY_UPDATE are written back with it, so they don't add to the region either.

How the runtime keeps the region, measured on Windows 11 with the RTX 4070 Ti (the probe is in
`d3d9_step8_dirty_regions/probe`), and what we copy:
- **2D and volume textures** keep up to 6 rects or boxes, as they were added: the same rect twice,
  or a rect inside another, counts twice. The 7th makes the whole texture dirty. Before step 8 we
  kept the box around them, so our shadows took texels the GPU never received.
- **Cube faces** each keep one rect, which grows to cover everything added to the face. 7 rects on
  a face copy the box around them, not the whole face.
- **Mips:** each rect is scaled to the level, rounding outwards (level 1 of (10,12)-(13,15) is
  (5,6)-(7,8)). Locks of other levels don't add to the region.
- **Read-only locks** of level 0 don't add to it, which the initial contents rely on: they lock
  system memory textures read-only.

Captures from before step 8 (version 0x1) still open. They have no dirty regions, so their system
memory textures replay entirely dirty, as before.

Tested in `d3d9_step8_dirty_regions.md` with `D3D9_Dirty_Regions`: passed, and the demo's GPU
checks agree natively and under RenderDoc, x64 and x86. Not checked: whether anything else adds to
the region, such as GetDC on level 0 or GetRenderTargetData into a level of a system memory
texture. They aren't tracked. Formats a D3DPOOL_DEFAULT texture can't have can't be cleared at
replay (a warning is logged), and their textures stay entirely dirty.

## Checking `D3D9_Resource_Contents` captures

`D3D9_Resource_Contents` should log "UpdateTexture copied only the dirty region", natively and
under RenderDoc; our shadow copies of D3DPOOL_DEFAULT textures assume that. In a capture of it, each `InitialContents` chunk names its object and holds its
subresources (A8R8G8B8 pixels, so each DWORD is 0xAARRGGBB, stored as bytes BB GG RR AA):
- managed texture (8x8, 4 levels): levels 0xFF111111, 0xFF222222, 0xFF333333, 0xFF444444, except
  level 0's (2,2)-(6,6), which has the *previous* frame's colour: 0xFF00FF00 (green) and
  0xFF0000FF (blue) alternate. The frame's `IDirect3DTexture9::UnlockRect` has the other one.
- D3DPOOL_DEFAULT texture (16x16, 2 levels, from the shadow): 0xFF203040, with 0xFFA0B0C0 in the
  top-left 8x8 of level 0 and 4x4 of level 1, and 0xFF5A5A5A at (12,12)-(16,16) of level 0 with
  the previous frame's colour at (13,13)-(15,15).
- render target texture (32x32): 0xFFFF0000 with the previous frame's colour in the top-left 16x16.
  The frame's `ColorFill` has the other one.
- multisampled render target (64x64, if 4x MSAA is supported): 0xFF00FFFF.
- cube texture (4x4): faces 0-5 are 0xFF000010, 0xFF000020 ... 0xFF000060.
- volume texture (4x4x4): slices 0xFF000100, 0xFF000200, 0xFF000300, 0xFF000400.
- DXT1 cube texture (4x4, added in step 8): each face one block with both endpoints the same R5G6B5
  colour, (5 * (face + 1), 63 - 8 * face, 3 * face). DXT1 volume texture (4x4x4): each slice one
  block of (0, 10 * (z + 1), 31 - 6 * z). The recycled texture is now Texture 44, not 42.
- managed vertex buffer: the default triangle. Default pool index buffer: 0, 1, 2. This one is
  D3DUSAGE_WRITEONLY, so it shows whether reading those back works.
- system memory surface (4x4): 0xFF5A5A5A with the previous frame's colour at (1,1)-(3,3).
- recycled texture (4x4): one colour, from the previous frame. It's released mid-frame, and a new
  one is created and filled in the frame (`CreateTexture` and `UnlockRect` chunks).
- automatic depth stencil: no subresources, and a note that D3DFMT_D24S8 can't be read back.
- the frame's `IDirect3DVertexBuffer9::Unlock` chunks: one with Flags 0x2000 (DISCARD) covering
  the first 4 quads, one with 0x1000 (NOOVERWRITE) at the offset of the 5th.

Tested (5fda0357f, Release x64, RTX 4070 Ti): all of the above matched. The recycled texture's old
instance held 0xFFFCFC87 and the new one got 0xFFFDFD88 in its `UnlockRect`. The DISCARD `Unlock`
covers the whole 840 bytes because the demo locks (0, 0); its last 168 bytes are the previous frame's
data. The wrapping checks, `D3D9_Simple_Triangle` and `D3D9_Frame_Start_State` were unchanged apart
from the new `InitialContents` chunks.

## Checking `D3D9_Capture_Edge_Cases` captures

The demo should log no errors, natively or under RenderDoc. The checks it makes after the draws
and state block calls that make a capture read something fail only in the captured frame, if
reading changed the application's state. In a capture:
- automatic depth stencil (D24S8): one subresource with a note that it was read back with the depth
  and stencil tests. DWORDs are depth << 8 | stencil: 0x4000005A at (0,0)-(100,100), 0xBFFFFFA5 at
  (100,0)-(200,100), 0xFFFFFF00 everywhere else.
- multisampled depth stencil (64x64, if 4x MSAA is supported): Depth 4, one slice per sample. Below
  the diagonal 0x80000033 in every sample, including the top row and left column; above it
  0xFFFFFF00, and pixels on the diagonal differ between slices.
- D16 surface (32x32): every pixel 0x7FFF. INTZ texture (32x32, if supported): 0x6000000F
  (0.375's level; captures before version 0x3 read 0x5FFFFF0F, see the known gaps).
- the depth levels' D24S8 depth stencil (64x64, if R32F textures are supported): the first 8
  pixels 0x60000000, 0xC0000000, 0, 0xFFFFFF00, 0x40000000, 0x80000000, 0xBFFFFF00 and
  0x55555500 (0.375, 0.75000006, 0, 1, 0.25, 0.5, 0.75 and 0.33333334). At the "Depth levels"
  draw its 64x64 render target is green (0xFF00FF00) everywhere.
- the recorded state block: before the frame, its `BeginStateBlock`, `SetRenderState`
  (D3DRS_TEXTUREFACTOR), `SetTexture` and `SetVertexShaderConstantF` chunks come just before its
  `EndStateBlock`. Its initial contents have one StateBlock element with D3DRS_TEXTUREFACTOR
  0xFF336699, Textures[0] the 4x4 texture and VertexShaderConstants.Float[20] (1, 2, 3, 4).
- the D3DSBT_PIXELSTATE state block: D3DRS_ALPHAREF 0x10 or 0x20, from the previous frame. The
  frame's `SetRenderState` before its `Capture` has the other one.
- the D3DSBT_ALL state block: VertexShaderConstants.Float[200] is (200, 201, 202, 203), since the
  demo refills it with `Capture()` every frame.
- the 4x4 texture locked across Present: one of the first chunks is its `UnlockRect`, with 16
  pixels of 0xFF00FF00 or 0xFF0000FF. Its initial contents (read once it's unlocked) are the same.
- `IDirect3DSurface9::ReleaseDC`: the 32x32 surface, 0x00123456 or 0x00654321 in the top-left
  16x16 (alternating between frames; GDI might leave the top byte 0) and 0x00808080 elsewhere.
- `GetFrontBufferData`: the display-sized surface, holding a copy of the screen.
- markers: `D3DPERF_BeginEvent` "Depth", `D3DPERF_SetMarker` "Multisampled", `D3DPERF_EndEvent`,
  `D3DPERF_BeginEvent` "State blocks", `D3DPERF_EndEvent`.

## Checking `D3D9_Reset_Capture`

Run it under RenderDoc for 70 frames or more. It should make two captures, and RenderDoc's log
should say "Device reset during a capture" twice:
- the in-app API capture of frame 30, which only has what came after the reset: the "After the
  reset" marker, a blue Clear and the triangle.
- a capture of frame 61. The triggered capture of frame 60 was reset half way through, so it's
  discarded and the next frame is captured instead. It has a single "Frame" marker, a red Clear and
  no reset.

Tested (fb546b03e, Release x64, RTX 4070 Ti): both demos matched, with no errors natively, under
RenderDoc or in the captured frame. That version also rounded depths written by Clear to the nearest
level, which only changed INTZ to 0x6000000F; it's since been removed, since the GPU doesn't keep
Clear's value as a float after all. The existing demos' automatic depth stencils read 0xFFFFFF00
where they're cleared to 1.0.

## Fixed

- The overlay used to restore the application's state with a `D3DSBT_ALL` state block it created
  each frame. Creating one stores copies of shader constants c0-c127 as c128-c255 (natively too, on
  an RTX 4070 Ti), so applying it corrupted applications using upper constants every frame. It also leaked stage 0 `D3DTSS_CONSTANT`
  (0xFFFFFFFF), which the state block didn't restore. It now saves and restores only what it changes.
  Tested: c200/c180 survive in `D3D9_Frame_Start_State`, c138/c148 stay zero, and `D3DTSS_CONSTANT`
  keeps the application's value. Nothing else in `BeginCaptureFrame` changed.

## Phase 3 test round

Phases 3a-3d were built (Development x64, no build errors) and tested from Python on Windows with an
RTX 4070 Ti; the report is `d3d9_phase3_report.md` in `test_reports/`. Four bugs blocked
testing; they were tested with workarounds, now replaced by these fixes:
- Shader bytecode came back empty on replay, so no capture loaded: `SERIALISE_ELEMENT_ARRAY` takes
  its count by value, so the length has to be serialised on its own. **This changes the capture
  format: captures made before it don't load.**
- `GetPaletteEntries` on a palette that was never set crashes inside d3d9 (on a D3D9Ex mixed-VP
  device) instead of failing, which crashed loading `D3D9_Frame_Start_State`. The replay now sets
  each captured palette before fetching the device's state, so only palettes that were set are
  ever read.
- Stencil was written back wrong (90 became 122): `StencilWritePS` added its 0.25 after dividing by
  the bit instead of before.
- Clears weren't replayed or listed. They now are, with render target 0 (or the depth stencil, for
  a depth-only clear) as the copy destination.

Since then:
- `d3d9_replay_check.py` saves `_first.png` and reads the depths at event 0, the frame's initial
  state, since the first event is often a Clear now that Clears replay.
- The disassembly matches fxc's three formatting differences (see phase 3d).
- `GetCBufferVariableContents` with a length of 0 read zeros, so scripts had to pass the
  descriptor's size (the UI does). The replay controller deliberately skips fetching any data for
  a length of 0: upstream made it mean an empty range, for D3D11 constant buffers bound with a
  size of 0 (the docstring's "0 to fetch the rest of the buffer" is out of date; `GetBufferData`
  itself still reads to the end for 0). That's left alone. D3D9's constant blocks aren't buffer
  backed and can't be bound partially, so D3D9's `FillCBufferVariables` now reads the stage's
  register file from the device itself when it's given no data, as GL does for bare uniforms.
  `def`/`defi`/`defb` literals still replace the registers they define. Passing the descriptor's
  size works as before. To check: `d3d9_pipestate_check.py` compares the two for every constant
  block a shader uses (see "Checking the pipeline state"). The retests (`d3d9_cbuffer_len0_retest.md`,
  `d3d9_followups_retest.md`) passed every VS float, int and bool block in `D3D9_Mesh_Output`, and
  the UI's constant buffer viewers for D3D9 and D3D11 are unchanged. Pixel shader blocks are
  covered by `D3D9_Simple_Triangle`'s third draw, whose pixel shader reads c#, i# and b# registers
  (see "Checking the pipeline state"). `d3d9_ps_constants_retest.md` passed its float, int and
  bool blocks, with the triangle at 96, 191, 0 natively and at replay, and the variable names in
  the constant buffer viewers.
- The one crash (a call through a null pointer) loading `D3D9Ex_Wrapping_Check`, once in 78 loads,
  wasn't D3D9's (`d3d9_d3d9ex_crash.md`). The test scripts call `rd.InitialiseReplay` inside
  qrenderdoc, which had already called it, and each call started a GPU enumeration thread without
  waiting for the last one. Replay drivers are only created after that thread is joined, but only
  the newest handle was kept, so two enumerations ran at once while the capture loaded. Their
  Vulkan proxy devices share the replay dispatch tables, which each creation zeroes and refills,
  and one thread called `EnumerateDeviceExtensionProperties` while it was null. Calling
  `InitialiseReplay` 6 times in a row crashed 9 runs in 20. `InitialiseReplay` now waits for any
  earlier enumeration, and doesn't enumerate again once it has found GPUs. Vulkan's shared tables
  are unchanged: they're safe while only one replay driver is created at a time. The retest
  (`d3d9_followups_retest.md`, of 3cff00146) had no crashes in 20 runs of the 6-call script and 20
  `D3D9Ex_Wrapping_Check` loads, every log had one set of proxy devices and no `d3d12_replay.cpp`
  assertion, and Settings still lists each GPU's APIs once.

The retest (`d3d9_phase3_retest.md`, of ea95bb75e) passed the four fixes, `_first.png`, the
Clear destinations, 23/23 shaders against fxc, the unit tests, 10 more `D3D9Ex_Wrapping_Check`
loads (the crash is now 1 in 18) and the UI checklist, except for these, now fixed:
- ps_1_4's `t#` source selectors: fxc prints `.xyzz` and `.xyww`, so there's no exception to the
  swizzle rule after all.
- Save Texture as PNG (UI and Python) wrote alpha 0 for X8R8G8B8 back buffers: the readback
  returned the X byte as it was, and RenderDoc reads it as alpha. The readback now sets the unused
  bits of X8R8G8B8, X8B8G8R8, X1R5G5B5 and X4R4G4B4 to 1, as sampling does. Saving formats other
  than 8-bit RGBA (16-bit, float, luminance, depth) used to log "isn't supported yet" and write
  the data unconverted. They're now converted on the CPU, with the black and white points. Block
  compressed formats still weren't (fixed in step 8, see "Texture viewer").
- The Pipeline State panel showed the Mesh View icon at its full size in the toolbar. It's now
  24x24. The topology diagram sat on the far right, after the declaration; topology and its
  diagram are now on their own left-aligned row above the declaration.
- Event Browser rows that link resources (`ReleaseDC(Offscreen Surface 32)`) were clipped. The
  list has uniform row heights, which Qt takes from the first row, and D3D9's first rows are plain
  text (Clear has no resource parameter), which is shorter than a row with links. The Event
  Browser's delegate made every row at least as tall as a line with links (removed again after
  retest 3, see below).
- Viewing a constants buffer (`VS float constants (c#)`) from the Resource Inspector didn't use
  the `float4` format the Pipeline State's Go button does. The buffers now carry the
  `__rd_format` annotation the Resource Inspector looks for.
- In one of three `D3D9_Reset_Capture` runs, frame 30's back buffer and automatic depth stencil
  kept their IDs from before the reset. Reset kept their wrappers when the new surfaces had the
  old ones' addresses, which happens when the new surface is allocated where the old one was. It
  replayed correctly only because the demo resets to the same size. Reset now always wraps them
  again.

Retest 2 (`d3d9_phase3_retest2.md`) passed everything except two UI items, now fixed:
- The IA topology diagram was still drawn at its SVG size. The D3D9 panel now scales it to two
  lines of text, keeping its aspect ratio.
- Event Browser rows drawn through RichResourceText (resource links, or any row with parameters
  when Show parameter names is on) are drawn low and clipped at this machine's DPI. D3D11
  captures do the same, so it's an existing qrenderdoc issue and not D3D9's. Neither attempted
  fix (a minimum row height, then a line height from the font) changed it in retest 3, so both
  were removed. The phase 3e retest's log found it: the rows are 14 pixels high (the font is 10),
  but the rich text document is 18 (the cells' 14px line height plus padding), or 20 with a
  resource link (its 16 pixel icon). RichResourceTextPaint only centred a document shorter than
  the row, and drew a taller one from the top, so its text sat low and its bottom was cut off. A
  taller document was then centred too, which retest 2 found better but still about 4 screen
  pixels low, with the link icon as tall as the row and no visible hover underline. Centring the
  document can't line its text up: its height includes the cells' padding and the icons, and
  where a fixed line height puts the text inside its line differs between Qt versions (on Qt 5.15
  the same code draws it 2 pixels high instead). A single line document is now placed so that its
  text's baseline is where a plain row in the same font puts it, with fractional offsets. An
  offscreen Qt 5.15 test matched plain rows exactly in 45 of 48 font, row height and scale
  combinations, and was 1 pixel off in the rest. Documents with several lines are still centred.
  Mouse hit testing uses the same offset, and a hovered link is underlined at the font's
  underline position. Retest 3 (`d3d9_phase3e_retest3.md`) confirmed it in D3D9 and D3D11: rich
  rows have the same baseline as plain rows, descenders are whole, and hover and clicks work
  anywhere on the row.
  The link and message icons in rich text are sized to the font and drawn smoothly. Retest 3
  measured the sizes: 1.25 times the ascent (10 pixels at the 8pt UI font) centres the icon on
  the capitals, so it's that, kept within one line and between 8 and 16 pixels. Cells holding only
  a ResourceId or GPU address used the 16 pixel icon, twice the rich text one in retest 3, so they
  now use the same size, centred on the name, and their row height hint follows it. Retest 4
  (`d3d9_phase3e_retest4.md`) measured 9 pixels, because the one line cap rounded the 9.64 line
  spacing down; it rounds up now. It also found those cells' hover area had shrunk to the text,
  which put the underline through the glyphs and left the top and bottom of the row dead. They now
  hover and click over the full cell height and underline at the font's underline position, as
  rich text does. Retest 5 (`d3d9_phase3e_retest5.md`) confirmed both in D3D9 and D3D11: 10
  pixel icons clear of the separators, underlines 1 pixel below the baseline, and hover and clicks
  working across the full row height. The probe
  (`util/test/richtext_probe`) had the same fonts, but rows 18 pixels high. The
  `RENDERDOC_RICHTEXT_LOG` and `RENDERDOC_RICHTEXT_STYLE` debugging variables used to find this
  have been removed.
- The white backgrounds on the `Depth` and `State blocks` markers are expected: the demo passes
  0xffffffff as their colour.
- The "Real D3D9 object ... already has a wrapper, replacing it" warning in one Reset run came from
  the automatic depth stencil. After Reset the new wrapper was made before the old one was
  released, so when the new surface reused the old address the old wrapper was still registered.
  Replay was fine (the newer wrapper wins), but the old wrapper is now released first.

Retest 3 (`d3d9_phase3_retest3.md`): the IA diagram and the Reset warning are fixed.

## Replay (phase 3a)

How it works is described at the top of `d3d9_replay_device.cpp`. In short: a device on a hidden
window replays through the same wrappers the application used, and wrappers created during replay
keep their captured IDs. Since step 8 it's the kind of device the capture was made with: D3D9Ex
for D3D9Ex captures, plain D3D9 otherwise (see "Replay device and SetLOD" below); until then it
was always D3D9Ex. The capture's implicit swapchains become additional swapchains, windowed, and
its automatic depth stencil a standalone one. On a plain device managed objects stay managed.
D3D9Ex has no managed pool, so there they go in the default pool. Default pool textures that
can't be rendered to are made D3DUSAGE_DYNAMIC where the driver allows, so they can be locked to
write and read them. Buffers lose D3DUSAGE_WRITEONLY. Depth stencils are written back with
`oDepth` and the stencil a bit at a time (`d3d9_depth.cpp`).

On its own, 3a gives the event browser, the resource list, the structured data and fetching data
from Python. The texture viewer is phase 3b and the D3D9 pipeline state phase 3c, below.

### Replay device and SetLOD

`IDirect3DBaseTexture9::SetLOD(L)` only works on D3DPOOL_MANAGED textures. Measured natively on
the RTX 4070 Ti with a probe (`d3d9_step8_setlod/probe`), it makes level L the texture's level 0
for sampling:
- MIPFILTER NONE reads level L; `texldl`, `tex2Dlod` and the other explicit LODs count from L;
  `D3DSAMP_MAXMIPLEVEL` M counts from L too, so the most detailed level read is L + M; the LOD
  bias applies as usual; with derivatives the LOD is λ - L, so magnification lasts up to λ = L.
  Sampling clamps at the last level, and a LOD past it is clamped to it (`SetLOD(9)` on a 7 level
  texture returns the old LOD and `GetLOD` then returns 6).
- Cube, volume and vertex textures behave the same way. On a default pool texture it does
  nothing and `GetLOD` returns 0.
- Raising MAXMIPLEVEL to L instead (on a default pool copy) isn't the same: it differed in 1588 of
  3024 2D samples, and about half of the cube, volume and vertex ones, since it clamps the LOD
  rather than moving level 0.

Until step 8 replay was always on a D3D9Ex device, which has no managed pool, so managed textures
went in the default pool and replay ignored SetLOD: every draw sampling such a texture read from
level 0 at replay. A SetLOD before the frame wasn't captured either, and the descriptors showed
mip 0 as the first.

Since step 8:
- **The replay device** is the kind the capture was made with (`D3D9InitParams::Ex`): a plain D3D9
  device for plain D3D9 captures, where managed textures and buffers stay managed and SetLOD
  works on the GPU as it did in the program; a D3D9Ex device for D3D9Ex captures, which can't have
  managed objects and need it for their Ex calls. The `D3D9_ForceReplayOnExDevice` config
  setting (qrenderdoc's Tools, Settings, Core, Config Editor, under D3D9) replays plain D3D9
  captures on D3D9Ex as before, with SetLOD ignored. Each LOD it ignores is then a debug message
  (High, Unsupported Configuration, in Errors and Warnings): a managed texture's nonzero LOD at
  the frame's start (event 0), and each SetLOD in the frame to a nonzero LOD (at its event),
  naming the texture, the level the program read from and the setting. `ReplayCreate` records the
  managed objects it moved to the default pool, and only those are reported.
- **Device loss:** a plain D3D9 device can be lost when another program takes the display (going
  fullscreen, changing the display mode). D3D9Ex devices aren't, which is probably why replay used
  one. Recovering would mean releasing and recreating every default pool object, the capture's and
  replay's own, so it isn't done: `FatalErrorCheck` checks `TestCooperativeLevel` and reports
  the device lost, saying it was most likely another program going fullscreen, and the capture has
  to be opened again. Only replay is affected: RenderDoc creates no D3D9 device of its own while
  capturing, and has none to lose until a capture is opened. Tried in `d3d9_step8_setlod.md`, with
  a program taking exclusive fullscreen at another resolution for 4 seconds:
  - a replaying plain D3D9 device was lost within 0.7 seconds. Replay went on without crashing,
    and qrenderdoc showed its "Device Lost error" dialog with the message;
  - opening a capture while the program was fullscreen failed: a plain D3D9 device can't be created
    then (`D3DERR_DEVICELOST`), which is reported as such. Once the program had exited it opened;
  - with `D3D9_ForceReplayOnExDevice` set, neither happened.
- **Captures** from version 0x4 hold each texture's LOD as the frame started in its initial
  contents (`D3D9InitialContentsData::LOD`). SetLOD reads the initial contents before changing
  the LOD, as locks do, and replay sets the LOD again when it applies them, which also undoes
  SetLOD calls in the frame when replaying from its start. Older captures have no LOD, so their
  textures start the frame at 0.
- **Descriptors** start at the LOD's level, with that many fewer mips. `MAXMIPLEVEL` (shown as the
  sampler's minimum LOD) is still the value set, which counts from the LOD's level. The D3D9
  pipeline state's samplers have the bound texture's LOD (`D3D9Pipe::Sampler::textureLOD`), and the
  D3D9 Pipeline State panel shows it in the textures' Mips column ("7 (LOD 4)").
- **The texture viewer** samples managed textures directly now, as it does default pool ones, so it
  sets the LOD to 0 while it does (`ScopedBaseLOD`) and back afterwards, or levels above the LOD
  would show the LOD's level. Custom display shaders do the same. Pick pixel, min/max, the
  histogram and saving read the levels with locks, which SetLOD doesn't affect.
- **VS Out** emulates `texldl` with the levels from the LOD's on (`ReadVertexTexture` in
  `d3d9_postvs.cpp`), so the LOD and MAXMIPLEVEL count from it as on the GPU.

Tested in `d3d9_step8_setlod.md`, with the new `D3D9_Texture_LOD` test: passed, and every other
D3D9 test passed with their plain D3D9 captures replayed on a plain D3D9 device, x64 and x86. Not
tried: derivatives (the test samples at explicit LODs), other GPUs, and games.

Known gaps:
- Multisampled render targets are written back by copying their resolved contents into a
  non-multisampled render target and StretchRect-ing that into the multisampled one. If the driver
  doesn't allow that, a warning is logged and the contents stay as they are.
- Default pool volume textures that can't be made dynamic can't be written or read.
- Textures replay made dynamic are the destination of any in-frame UpdateTexture and UpdateSurface
  calls. That's allowed as far as I know, but hasn't been tried.
- (Fixed in step 8: in-frame UpdateTexture copies the dirty region the capture had, see "Dirty
  regions".)
- D24FS8 and D3DMULTISAMPLE_NONMASKABLE depth stencils aren't written back (they weren't read
  either). (Fixed in step 8: the 0.375 D24 value landed one level off, see the known gaps in
  resource contents.)
- (Fixed in 3b: output window screenshots, `GetOutputWindowData`, are implemented.)

### Checking replay

`util/test/d3d9_replay_check.py` opens a capture with the Python module, prints its events and
textures, saves the back buffer at the start of the frame (event 0, before anything in it has
replayed) and at the last event as `<capture>_first.png` and `<capture>_last.png`, saves it again
at the last event with `SaveTexture` as `<capture>_saved.png` and prints its alpha range (255-255
for an X8R8G8B8 back buffer), and prints the depth stencils' values at the start of the frame, which are their
initial contents as written back at replay (in D3D9's layout, depth << 8 | stencil, as listed
above). `--all` also steps through every action. To run it from a build:

```
set PYTHONPATH=<build>\x64\Release\pymodules
set PATH=<build>\x64\Release;%PATH%
python util\test\d3d9_replay_check.py capture.rdc --all
```

What to look for:
- every demo's capture loads, in the script and in the UI, and the event browser shows its calls
  with draws, clears, copies and presents as actions, and D3DPERF markers as regions
  (`D3D9_Capture_Edge_Cases` has "Depth" and "State blocks").
- `<capture>_last.png` looks like the application's window when it was captured, without the
  overlay text. `<capture>_first.png` is the previous frame, with the overlay text.
- `D3D9_Capture_Edge_Cases`: the depth values at the start of the frame match the ones listed for its
  initial contents above (0x4000005A, 0xBFFFFFA5 and 0xFFFFFF00 for the automatic depth stencil,
  0x80000033 and 0xFFFFFF00 in each sample of the multisampled one, 0x7FFF for D16, 0x6000000F for
  INTZ).
- RenderDoc's log has no errors, and no "Couldn't write the contents" warnings except for the
  gaps above.

## Texture viewer (phase 3b)

This replaces the 3a notes above about `RenderTexture` and
`GetOutputWindowData` not being implemented.

How it works:
- `d3d9_rendertexture.cpp`: `RenderTexture`, `RenderCheckerboard`, `RenderHighlightBox`,
  `GetOutputWindowData`. All drawing happens on the real device, into the bound output window.
  `WrappedD3DDevice9::SaveReplayDrawState`/`RestoreReplayDrawState` read the device state before
  and put it back after, with the render targets and the bindings the wrappers track, the same way
  `d3d9_depth.cpp` does. The shaders are SM3, compiled with D3DCompile on first use.
- A subresource is displayed one of three ways (the comment at the top of the file has details):
  textures in D3DPOOL_DEFAULT (and D3DPOOL_MANAGED since step 8, see "Replay device and SetLOD")
  whose format the sampler returns as described are sampled directly,
  with a channel matrix that moves the channels to where the format's description has them (L8
  samples as LLL1 and shows as L001); render target surfaces in those formats (back buffers,
  standalone render targets) are copied into a texture with StretchRect, which also resolves
  multisampled ones; everything else (depth stencils, INTZ/DF16/DF24, P8, A4L4, R3G3B2, L6V5U5,
  X8L8V8U8, A2W10V10U10, CxV8U8, YUY2/UYVY, the RGBG formats, ATI1/ATI2, R8G8B8, system memory and
  scratch textures, offscreen plain surfaces) is read with `ReadSubresource`, decoded on the CPU and
  uploaded to an A32B32G32R32F texture.
- The display shader is D3D11's in SM3 form: range, channel masks, mip, slice, cube face, volume
  slice, flip, RGBM, YUV decode, NaN/inf/negative and clipping overlays, gamma, alpha blended over
  the checkerboard. Output windows are written with `D3DRS_SRGBWRITEENABLE` where X8R8G8B8 supports
  it (like D3D11's sRGB output windows); otherwise the shader encodes sRGB itself and blending
  happens in gamma space. `ClearOutputWindowColor` encodes its linear colour to sRGB for the same
  reason, since `ColorFill` writes it as it is.
- `d3d9_pixel.cpp`: `PickPixel`, `GetMinMax` and `GetHistogram` run on the CPU over the decoded
  subresource (decoders for every format listed above, BCn through compressonator). Textures the
  CPU can't read (D3DPOOL_DEFAULT ones replay couldn't make dynamic) are drawn raw through the
  display shader into a float render target and read back instead. Decoded data is cached per
  resource, mip, slice and sample, and dropped on every `ReplayLog`.
- Decoded values use the channels the format is described with: luminance is red, A8L8 and A4L4
  alpha is green, L6V5U5 and X8L8V8U8 are (U, V, L, 1), CxV8U8 has its computed C in blue, YUV is
  (Cr, Y, Cb, 1) which "decode YUV" turns into RGB, depth is red and stencil is green (as
  stencil / 255, like the other APIs). P8 and A8P8 are indices (and alpha) as integers.
- `D3D9MakeResourceFormat` now also describes P8/A8P8 (R8/R8G8 UINT), A4L4 (R4G4), CxV8U8
  (R8G8_SNORM), A2W10V10U10 (R10G10B10A2 SNORM) and D15S1 (depth). The rest that RenderDoc has no
  format for (R3G3B2, A8R3G3B2, L6V5U5, X8L8V8U8, UYVY, the RGBG formats) are Undefined with four
  UNORM channels, and still display.
- Saving as PNG, JPG, BMP, TGA, HDR or EXR (`GetTextureData` with a remap) converts on the CPU,
  with the black and white points. 8-bit RGBA only has its channels reordered, and other formats
  RenderDoc describes are converted texel by texel from their raw data. Block compressed (DXT1-5,
  ATI1, ATI2), Undefined and YUV formats are converted from the decoded texels picking uses
  (`GetDecoded`), a face or a volume's depth slice at a time, so a saved PNG has the values the
  texture viewer picks. YUV is saved as (Cr, Y, Cb, 1), not converted to RGB. Before step 8 these
  formats wrote the compressed data as if it were RGBA, plus whatever memory followed it. Tested in
  `d3d9_step8_dxt_png.md`: passed, against the GPU's samples. YUV formats weren't tested, since the
  RTX 4070 Ti doesn't create YUY2 or UYVY textures. Saving as DDS is unchanged: block compressed
  data is saved as it is.
- `d3d9_rendermesh.cpp`: `RenderMesh` for the mesh viewer's input data. Positions (and the
  secondary element) are decoded on the CPU with the index buffer expanded, into a vertex buffer of
  our own, cached per draw until the next replay; D3D9 can't declare every vertex format the viewer
  is given. Solid, wireframe, lit (face normals from screen space derivatives, D3D9 has no geometry
  shaders), secondary, exploder, other draws in the pass, the highlighted vertex and primitive, the
  bounding box and axis markers are drawn. Buffer contents come from 3a's `GetBufferData`.

Known gaps:
- The mesh viewer's inputs come from the pipeline state (3c): the vertex declaration's elements,
  the streams' offsets and strides, and the index buffer, with the draw's start index and base
  vertex from its action. Post-transform data is 3e, below.
- (Fixed in 3e: `DrawPrimitiveUP` and `DrawIndexedPrimitiveUP` data is now kept at load and
  presented as pseudo buffers, see "Mesh output" below.)
- Multisampled colour targets are only shown resolved, whichever sample is picked. Multisampled
  depth stencils show each sample.
- (Since step 3.) Custom display shaders are supported, see "Custom display shaders". The
  overlays are in phase 3e (below).
- P8 and A8P8 show their indices, not the palette colours.
- (Fixed after `d3d9_formats_d3dperf_test.md`.) ATI2 was decoded like BC5, with the first half of
  each block as red. D3D9 samples the second half as red and the first as green, so the decode and
  `GetTextureData` (which describes ATI2 as BC5) now swap the halves. Retested in
  `d3d9_formats_retest.md`: passed. That retest found the decode gave blue 0 where the GPU samples 1;
  the decode now gives 1 (`ff8a6dd08`). Retested in `d3d9_formats_retest.md` ("ff8a6dd08: ATI2
  blue"): passed, with blue compared, and the texture viewer picks 0.658824, 0.486275, 1, 1 at
  texel 0,0. `GetTextureData`'s data, and so a saved DDS, is still BC5 and has blue 0.
- (Fixed after `d3d9_formats_d3dperf_test.md`.) Drivers report ATI1 and ATI2's lock Pitch as one byte
  per pixel column (16 for a 16 wide level), less than a row of their blocks, while the GPU reads the
  blocks tightly packed. Capture copied only Pitch bytes of each row, so most of the texture was
  lost. Reading, recording and writing locks of these now use the size of a row of blocks when the
  reported Pitch is smaller (`D3D9LockedRowPitch`). Locks of part of an ATI1/ATI2 level aren't
  tested: where the runtime puts the region's first block isn't known. Retested in
  `d3d9_formats_retest.md`: whole-level locks passed.
- (Fixed after `d3d9_formats_d3dperf_test.md`.) DXT2-5 colours were decoded on the CPU with DXT1's
  3-colour palette when the first endpoint isn't bigger, which only DXT1 has. This affected pick
  pixel and the texture viewer's values, not the GPU sampling at replay. Retested in
  `d3d9_formats_retest.md`: passed.
- D32 depth is read back to 24 bits and described as D32_FLOAT by 3a, so its raw data in the
  buffer view of the texture looks wrong, though display and pick pixel are right. D24FS8 and
  D3DMULTISAMPLE_NONMASKABLE depth stencils can't be read, so they don't display.
- The texture viewer and mesh viewer need shader model 3 hardware. Linear filtering when zoomed
  out is only used for natively sampled formats that support it; decoded ones are always point
  sampled.
- Textures in the CPU path are read back and decoded whenever the event changes, which can be slow
  for big depth stencils (they're read with the depth tests).
- At an event between `BeginStateBlock` and `EndStateBlock` nothing is drawn (the texture and mesh
  viewers stay empty and their depth isn't cleared, a warning is logged once), since our state
  calls would be recorded into the application's state block instead of reaching the device.
  Pick pixel still works for textures the CPU can read, other than depth stencils.

What to test on Windows (all in the UI unless noted):
- Open the `D3D9_Simple_Triangle` capture, select the Present and open the back buffer: the
  triangles show on the grey background (green in the middle, magenta in the bottom left, and
  96, 191, 0 in the bottom right), the thumbnail strip shows the back buffer, and hovering
  shows the right colours in the pixel picker (the background picks as 0.2, 0.2, 0.2, 1, which is
  0x33 in each byte). Zoom, flip, channel toggles, range sliders, the histogram and auto-fit range
  all work, and Save Texture as PNG works.
- Step backwards through the events: the back buffer changes with each draw, and the replay is
  unaffected afterwards (drawing the triangle again at the last event looks the same as before
  opening the texture viewer).
- `D3D9_Resource_Contents`: its textures display with the contents its log describes, each mip
  and cube face selectable, volume slices selectable, and textures in every pool it uses display.
- `D3D9_Capture_Edge_Cases` at the first event: the automatic depth stencil shows depth in red with
  pick pixel values 0.25 / stencil 90 (0x4000005A), 0.75 / 165 (0xBFFFFFA5) and 1.0 / 0
  (0xFFFFFF00); each sample of the multisampled one 0.5 / 51 (0x80000033) and 1.0 / 0; D16 about
  0.49999 (0x7FFF); INTZ 0.375 / 15 (0x6000000F). Min/max over the automatic depth stencil gives
  0.25 to 1.0 for depth.
- A real game with DXT, A8L8/L8, float render targets and a depth stencil: compressed textures
  match the game, float targets show values outside 0-1 with the range slider, depth shows with
  auto-fit. `GetMinMax`/`GetHistogram` and pick pixel agree with what's displayed.
- From Python (see `d3d9_replay_check.py` above): `controller.PickPixel(tex, x, y, sub, CompType.Typeless)`
  returns the same values as the UI, and `GetMinMax`/`GetHistogram` return results instead of
  zeros.
- RenderDoc's log has no "Couldn't decode", "Couldn't copy" or "debug shaders" errors, except for
  the formats listed in the gaps.

### Checking texture formats

`D3D9_Texture_Formats` creates a 16x16 managed texture in each of 48 formats the GPU can sample
(every format `d3d9_pixel.cpp` decodes, apart from depth stencils), fills it with pseudo-random data
(halfs and floats from 1/32 to 2 in magnitude), and draws each one 1:1 with point sampling into an
A32B32G32R32F render target, inside a marker named `<format> at x,y`. Formats the GPU doesn't
support get a `Not supported: <format> (...)` marker instead. On the first frame it writes the
render target to `D3D9_Texture_Formats_reference.txt` in its tmp folder (`util\test\tmp\D3D9_Texture_Formats`,
or `<dir>\D3D9_Texture_Formats` with `--tmp <dir>`; `_reference_rdoc.txt` when it runs under
RenderDoc), which is what the GPU's sampler returned for every texel. The `D3D9_Texture_Formats`
test does all of this.

`util/test/d3d9_formats_check.py capture.rdc [reference.txt]` then compares, for each format:
- RenderDoc's decoding (`PickPixel` on the texture, what the texture viewer shows) with the
  reference. Formats decode to the channels they're described with, which isn't always how D3D9
  samples them (L8 samples as LLL1 and decodes as L001), so the script maps decoded channels to
  sampled ones per format. ATI1 compares red only, and ATI2 red, green and blue: a swapped ATI2 shows as
  `decoded r = GPU g` and `decoded g = GPU r`. P8, A8P8, YUY2 and UYVY aren't compared (palette
  indices, and YUV decoded as Cr, Y, Cb), only printed. The tolerance is 0.01, 0.03 for the block
  formats (NVIDIA's DXT green and BC4/BC5 6-value mode differ from the spec's interpolation by up to
  0.024) and 1e-5 for float formats.
- the render target at replay with the reference, which checks the capture reproduces each
  texture's data and the GPU samples it the same way at replay.

It ends with the passed, failed and uncompared formats, the formats the GPU doesn't support, and
the render target result.

The first run (`d3d9_formats_d3dperf_test.md`, RTX 4070 Ti, 31 formats supported) passed 25 formats
and failed DXT2-5, ATI1 and ATI2, and the render target at replay differed for ATI1 and ATI2. The
three causes above (ATI2's channel order, ATI1/ATI2 lock pitch, DXT2-5's palette) are fixed, and
the demo now writes ATI1/ATI2 rows tightly packed too. The retest (`d3d9_formats_retest.md`)
passed all 31 formats and the render target at replay, and the reference the demo writes under
RenderDoc is byte-identical to the native one. ATI2's blue wasn't compared then; it is now, and
the decode's blue changed from 0 to 1 to match the GPU. The retest of that (same report, section
"ff8a6dd08: ATI2 blue") passed all 31 formats with ATI2's r, g and b compared.

## Pipeline state (phase 3c)

Captures now present themselves as `GraphicsAPI.D3D9` (`IsD3D()` is true for it, so the UI uses
D3D naming), with their own pipeline state, `D3D9Pipe::State`
(`renderdoc/api/replay/d3d9_pipestate.h`, `renderdoc.D3D9State` in Python, from
`ReplayController.GetD3D9PipelineState()` and `CaptureContext.CurD3D9PipelineState()`), and their
own pipeline state panel (`qrenderdoc/Windows/PipelineState/D3D9PipelineStateViewer.*`).

How it works (`d3d9_pipestate.cpp`):
- `SavePipelineState` builds the state from the replay device after the replay controller has
  replayed to the event. Object bindings (textures, streams, index buffer, shaders, vertex
  declaration, render targets, depth stencil) come from the wrapper's tracked bindings, so they
  carry the captured IDs. Everything else is read back from the real device with
  `D3D9FetchDeviceState`, the same function capture uses. A declaration made by `SetFVF` is read
  from the declaration the runtime made for it, and the FVF code is listed too.
- The topology is the `PrimitiveType` of the draw at the event, read from its chunk in the
  structured data, and `Unknown` for events that aren't draws.
- D3D9-specific enums (texture stage operations and arguments, fog modes, declaration types and
  usages...) are strings without their prefix, e.g. `MODULATE`, `TEXTURE | COMPLEMENT`, `FLOAT3`,
  `TEXCOORD`. Generic ones use RenderDoc's enums (CompareFunction, BlendMultiplier...). Front faces
  are clockwise, so `D3DCULL_CCW` is `CullMode.Back` and `D3DCULL_CW` is `CullMode.Front`.
  `renderStates` lists every render state with its raw value.
- Blending: each of the four `blends` has the shared blend state with that target's write mask
  (`D3DRS_COLORWRITEENABLE` to `D3DRS_COLORWRITEENABLE3`). `PipeState.GetColorBlends()` returns
  them as they are, and `PipeState.IsIndependentBlendingEnabled()` is true when the write masks
  differ between targets, so a script that only reads the first entry when it's false doesn't miss
  them.
- The descriptors live in one virtual descriptor store, like D3D11: descriptors 0-20 are the
  samplers (texture and sampler states together) numbered like `D3D9SamplerToSlot` (pixel 0-15,
  DMAP 16, vertex 17-20), 21-26 the shader constants.
- Shader constants are presented as six pseudo buffers, listed as resources: "VS float constants
  (c#)", "VS integer constants (i#)", "VS boolean constants (b#)", and the same for PS. Each holds
  the stage's whole register file from register 0: a float4 per c#, an int4 per i#, a uint32 (0 or
  1) per b#. `GetBufferData` on them reads the replay device's current constants, so
  `GetCBufferVariableContents` works unchanged: the constant block descriptors point at them.
  Given a length of 0 (no data), D3D9's `FillCBufferVariables` reads the same registers from the
  device itself.
  `D3D9Shader.floatConstantsBuffer` etc. give their IDs directly.
- Descriptor accesses (`GetDescriptorAccess`): with reflection (phase 3d), the shader's constant
  blocks map to the pseudo buffer of their register set, which is the block's `fixedBindNumber` (0
  float, 1 integer, 2 boolean), and its samplers and read-only resources to their sampler register
  (`fixedBindNumber`; a SM3 vertex shader's s0-s3 are the vertex texture samplers). Without reflection, every sampler with a texture bound that the stage can use is
  listed with the sampler register as its index. Without a pixel shader, the texture stages up to
  the first disabled one are listed. A texture on the displacement map sampler is listed for the
  vertex stage.

Known gaps:
- Phase 3d provides the reflection. When a shader has none (`GetShader` returns NULL, e.g. its
  bytecode wasn't kept), it can't be viewed or saved from the panel, all bound textures count as used, every vertex element counts as used, and the
  constants rows open the raw registers in the buffer viewer (`float4 c;`, `int4 i;`, `uint b;` per
  row) instead of the shader's variables.
- (Implemented in step 3: `GetUsage`, see "Resource usage".)
- The buffers' sizes are the register counts `D3D9FetchDeviceState` found at load time: the
  device's VS float constants (256 with hardware vertex processing, 8192 for software vertex
  processing devices while in software mode), 224 PS float constants on SM3 hardware, 16 int and
  16 bool (2048 VS ones in software mode). Reading them always returns what the device has at the
  time, so a capture that switches software vertex processing mid-frame can read a different size.
- (Since step 4.) Shader editing is offered, see "Shader editing".
- Remote replay presents `localRenderer` D3D9, which has no proxy texture support, so remote
  replay of D3D9 captures probably won't display textures.
- (Fixed in step 8: `SetLOD` on managed textures wasn't reflected in the descriptors' first mip,
  see "Replay device and SetLOD".)

### Checking the pipeline state

`util/test/d3d9_pipestate_check.py capture.rdc [eventId]` prints the D3D9 pipeline state at every
draw (or only at `eventId`, with every render state too), through both `D3D9State` and the generic
`PipeState`, and reads the constants. Run it like `d3d9_replay_check.py`.

For every constant block a shader uses it also calls `GetCBufferVariableContents` twice, with the
descriptor's `byteSize` and with a length of 0, and prints
`constant block N length 0: same V variables (Z non-zero)` or `MISMATCH` with the differing
variables. The last line should be `GetCBufferVariableContents length 0 matched the descriptor size
everywhere`. A `D3D9_Mesh_Output` capture covers VS float, int (the loop count) and bool blocks.
`D3D9_Simple_Triangle`'s third draw ("Pixel shader constants", in the bottom right) covers PS
ones: its ps_3_0 shader reads c5 = (0.5, 2, 1, 1) and c9 = (0.4, 0.2, 0, 0), loops i0 = (4, 0, 1,
0) times and branches on b3 = TRUE, so the triangle is 96, 191, 0 in the back buffer (191, 96, 0
would mean the bool was read as FALSE, and black that the loop didn't run). fxc won't loop over an int
uniform, so the shader has a literal count of 4 and the demo removes the `defi i0` fxc writes for
it (`CompileLoop` in `d3d9_test.cpp`, which `D3D9_Mesh_Output` uses too); the demo log warns if
there was none. Tested on Windows in `d3d9_ps_constants_retest.md`. A block with 0 non-zero variables
where the application sets values would mean both calls read zeros, so check the counts aren't all
0.

What to look for, in the UI's Pipeline State window and in the script:
- the capture's API shows as D3D9, the Pipeline State window shows the D3D9 panel with IA, VS, RS,
  PS, OM and an isolated "Render States" stage, and nothing errors in RenderDoc's log.
- `D3D9_Simple_Triangle`: at the draw, the topology is TriangleList with the triangle diagram, the
  vertex elements match the demo's declaration (or its FVF, with "From FVF 0x..."), the stream 0
  row shows its vertex buffer with the demo's stride, and double-clicking it opens the buffer viewer
  showing the vertices. The mesh viewer shows the triangle's inputs (PipeState.GetVertexInputs).
- shaders: the VS and PS rows name the shader objects with their shader model (e.g. `vs_3_0`),
  and clicking them opens the disassembly with reflection (phase 3d). The Constants rows list the three register sets (256 float, 16
  integer and 16 boolean registers for a hardware VS, 224/16/16 for a SM3 PS); double-clicking
  the float row opens the buffer viewer, and the values match what the demo set
  (`D3D9_Frame_Start_State` sets c200 and c180, which should show there).
- `D3D9_Frame_Start_State`: the render, sampler and texture stage states, transforms, lights,
  material and clip planes it sets at frame start show up in the matching tables (and in the Render
  States list with their raw values), including D3DTSS_CONSTANT on stage 0.
- textures: the textures bound to sampled slots show in the VS/PS Textures tables with their sizes
  and formats, and in the texture viewer's inputs strip (once 3b displays textures). Double-clicking
  opens them in the texture viewer. Sampler states match what the demo set.
- output merger: render target 0 is the back buffer (or the render target texture, with its mip),
  the depth row the depth stencil, and the blend, alpha test, depth and two-sided stencil states
  match the demo's. The texture viewer's "follow" outputs show the same targets.
- fixed function draws: with no pixel shader, the Texture Stages table shows the enabled stages and
  the texture viewer's inputs strip shows their textures; with no vertex shader the lighting,
  transform and light tables aren't in italics.
- Python: `controller.GetD3D9PipelineState()` is a `renderdoc.D3D9State`, `GetD3D11PipelineState()`
  is None, and `controller.GetPipelineState().GetOutputTargets()`, `GetVertexInputs()`,
  `GetVBuffers()`, `GetIBuffer()` and `GetPrimitiveTopology()` agree with it. In the UI's Python
  shell `pyrenderdoc.CurD3D9PipelineState()` returns the same state.
- the Export button writes an HTML file with a section per stage.

## Shaders (phase 3d)

Each vertex and pixel shader's bytecode is kept as it's created at replay
(`Serialise_CreateVertexShader` and `Serialise_CreatePixelShader` call `D3D9Replay::AddShader`),
and parsed once. Shaders created during the frame are created again on every replay of it; the
first one is kept, since the replay controller holds on to its reflection.

The work is in platform-neutral files with their own token definitions, no Windows headers:
- `d3d9_bytecode.*` - the parser and disassembler. Shader model 2 and 3 instructions store their
  length; 1_x ones don't, so their lengths come from an opcode table (with `tex` and `texcoord`
  taking a source from ps_1_4). Parameter tokens are checked to have their top bit set, which
  catches a wrong length instead of decoding the next instruction as parameters. On bad bytecode
  parsing stops at the first problem and keeps what it got; the disassembly shows those
  instructions and then the error. It handles comments, swizzles, write masks, source modifiers
  (`-`, `1 -`, `!`, `_bias`, `_bx2`, `_x2`, `_dz`, `_dw`, `_abs`), destination shifts and
  modifiers (`_x2`..`_d8`, `_sat`, `_pp`, `_centroid`), predicates, relative addressing (vs_1_1's
  implied `a0.x` and the extra address token in 2_0 and later), `dcl` usages and sampler types,
  `def`/`defi`/`defb`, ps_1_x co-issue (`+`), and the version-specific register names (`a0` or
  `t#` for type 3, `oT#` or `o#` for type 6, `c2048`+ for the extra constant types).
- `d3d9_shader_reflect.*` - the constant table (`CTAB` comment, the D3DXSHADER_CONSTANTTABLE
  layout) and `ShaderInfo`, which builds the ShaderReflection and fills constants. Every offset in
  the table is bounds checked and type nesting is limited, since it's untrusted data.
- `d3d9_shaders.cpp` - the `D3D9Replay` functions: `GetShaderEntryPoints` (always `main`),
  `GetShader`, `GetDisassemblyTargets` (one, "D3D9 Bytecode"), `DisassembleShader` and
  `FillCBufferVariables`.

Shaders have their own encoding, `ShaderEncoding::D3D9Bytecode`.

The disassembly is in the fxc / D3DXDisassembleShader style: the constant table as fxc prints it
("Generated by", "Parameters", "Registers"), then the version and one instruction per line,
indented 4 spaces and 2 more inside `if`, `loop` and `rep`, with a co-issued instruction's `+` two
columns to the left (`  + mov r0.w, ...`). As fxc prints them, source swizzles have one letter when
they replicate a component (`.xxxx` is `.x`) and all four otherwise (`.xyww`), ps_1_4's `t#`
sources included (the documented `.xyz` and `.xyw` are `.xyzz` and `.xyww`). The complement
modifier is `1-v0.w`. `dcl` leaves off usage index 0 (`dcl_texcoord`), relatively
addressed registers are `c4[a0.x]` and `v0[aL]`, and `def` floats have 9 significant digits. Since
step 5.1 the disassembler can also give the line each instruction is on, for the shader
debugger (see "Stepping the interpreter"); the unit tests check it on every disassembly they
make.

Reflection, which is what phase 3c's pipeline state builds on:
- Constants are up to three constant blocks, only for the register sets the shader uses, in this
  order: "Float constants (c#)", "Integer constants (i#)", "Boolean constants (b#)". Each block's
  `fixedBindNumber` is its set (0 float, 1 integer, 2 boolean, `D3D9BC::ConstantSet`) and
  `bufferBacked` is false. Variables are at register * 16 bytes for float and integer registers and
  register * 4 for booleans, and `FillCBufferVariables` takes that set's whole register file from
  register 0 (float4s, int4s, or a uint32 0/1 per boolean). The shader's `def`, `defi` and `defb`
  literals are applied on top of the data, since the shader reads them rather than the device's
  constants, and padded out if the data is shorter. The blocks aren't buffer backed, so the buffer
  viewer shows these variables as `FillCBufferVariables` returns them, without byte offsets, and
  doesn't offer a custom format for them; D3D11's constant buffer packing it picks for D3D APIs
  isn't used to lay them out.
- With a constant table, variables have their HLSL names and types: structs, arrays, matrices
  (`row_major` ones are row major, otherwise each register is a column), and default values for
  scalars and vectors of up to 2 components (the reflection's default is 64 bits). A variable's base type is what its register set holds, so an `int` or
  `bool` the compiler put in `c#` registers is a float. Arrays are cut to the registers the
  compiler allocated (`RegisterCount`), as the registers after the last one used can belong to
  something else.
- Literals, and registers the code reads that the table doesn't describe, are variables named by
  register (`c30`, `i0`, `b7`). Without a table that's every constant. A relatively addressed
  constant without a table is an array from its base register up to the next register used for
  something else, or the last register.
- Input and output signatures come from `dcl` (vs inputs, vs_3_0 outputs, ps_3_0 inputs including
  `VPOS` and `VFACE`) or from the registers used: before vs_3_0 `oPos`, `oFog`, `oPts`, `oD#` and
  `oT#` are POSITION, FOG, PSIZE, COLOR# and TEXCOORD#; ps_2_x's `v#` and `t#` are COLOR# and
  TEXCOORD#; ps_1_x's texture coordinates are the `t#` its texture instructions fill (or read, in
  ps_1_4), and its output is r0 as COLOR0. `oC#` and `oDepth` are COLOR# and DEPTH. Semantic names
  are D3D9's (POSITION, TEXCOORD, COLOR...), `regIndex` is the register number.
- A register can be declared with two or more semantics (vs_3_0 outputs and ps_3_0 inputs:
  `dcl_texcoord0 o1.xy`, `dcl_texcoord1 o1.zw`). Each declaration is an element of its own, in
  order of register and then first component. `regChannelMask` is the declaration's mask and
  `compCount` the number of components in it, as DXBC counts them (2 for `.zw`). Before step 8
  the last declaration replaced the others, and `compCount` went up to the mask's last component.
- Samplers are in `samplers` and in `readOnlyResources` (ImageSampler), with `fixedBindNumber` the
  sampler register and the constant table's name and array size, or `s#`. The texture type comes
  from the constant table or `dcl_2d`/`dcl_cube`/`dcl_volume`. ps_1_x has neither without a table,
  so its samplers are 2D, or cubes for `texm3x3tex`, `texm3x3spec` and `texm3x3vspec`.

Checked against the compiler:
- The forms this section once listed as unverified (modifier order such as `mul_x2_sat`, source
  modifiers before the swizzle, `dcl_texcoord1_centroid`, relative addressing in ps_3_0 inputs
  and vs_3_0 outputs) are identical to fxc's (`d3d9_phase3_report.md`), and step 4's assembly
  round trip covers every shader in the test captures.
- The constant table, against D3DX9_43's own reader (`d3d9_ctab_check.md`): 10 tables from
  D3DCompile (vs_2_0, vs_2_a, vs_3_0, ps_2_0, ps_3_0) and the legacy compiler (vs_1_1, ps_1_1,
  ps_1_4), with every kind of uniform, all with initialisers. For every constant, struct member
  and array element, the names, register sets, registers, classes, types and sizes match
  `ID3DXConstantTable::GetConstantDesc`, through the reflection for members and elements. Default
  values match what `SetDefaults` writes to a device's registers. 7 of the tables (the other 3
  only differ in their version) are in the `[d3d9]` unit tests (`d3d9_ctab_test_data.h`).
- Default values are stored as the registers' contents, not as the type's components packed
  together, which is how they were read before (`d3d9_ctab_check.md`): 4 DWORDs per register in
  the float and integer sets, with a vector or a matrix's row or column padded with zeros, and 1
  DWORD per register (0 or 0xFFFFFFFF) in the boolean set. An `int` in an integer register is
  stored as a loop's (count, 0, 1, 0), and a `bool` or `int` in float registers as a float. The
  table stores every register the type covers, even past the registers the compiler allocated;
  `SetDefaults` writes only the allocated ones. The packed reading was right for a single scalar
  or vector, which is all the reflection publishes (`ShaderConstant::defaultValue`, for up to 2
  components), but gave wrong values for arrays and structs of 2 scalars.

Known gaps:
- Without a constant table, how far a relatively addressed constant array goes is a guess.
- No shader debugging or source-level debug info. (Editing was added in step 4, see "Shader
  editing".) AMD's GCN ISA disassembly isn't offered: AMD's plugins only take DXBC/DXIL, SPIR-V
  and GLSL.
- `channelUsedMask` is approximate for instructions that aren't per component.

Tested: the unit tests in `d3d9_bytecode.cpp` and `d3d9_shader_reflect.cpp` (Catch, `[d3d9]`)
pass on Linux with AddressSanitizer and UBSan, built with `util/test/d3d9_shader_unit_tests.sh`.
They use hand-assembled shaders, since there's no SM1-3 compiler on Linux: every shader model
(vs_1_1, vs_2_0, vs_2_x, vs_3_0, ps_1_1, ps_1_3, ps_1_4, ps_2_0, ps_2_x, ps_3_0) with the
instructions and modifiers above, constant tables with structs, arrays, both matrix orders, every
register set and samplers, filling constants with literals, the signatures for each model, and
malformed input: empty and truncated shaders, bad versions, unknown opcodes, wrong lengths,
missing parameter bits, truncated constant tables, out of range offsets, a type containing itself,
and thousands of random shaders and tables. On Windows they run with
`renderdoccmd test unit "[d3d9]"` from a Development build. The Windows files were syntax checked
with clang and the MinGW headers.

### Checking shaders on Windows

To check, with the demos under `util/test/demos/d3d9/`:
- Capture `D3D9_Simple_Triangle` and open it. In the pipeline state (once 3c is in) or with the
  Python API (`controller.GetShader`, `controller.DisassembleShader`), the vertex and pixel shaders
  should have reflection: `POSITION`, `COLOR` and `TEXCOORD` inputs for the vertex shader, matching
  the vertex declaration, and `COLOR0` output for the pixel shader.
- Compare the disassembly with fxc's. Save the demo's shader source as `vs.hlsl` and run
  `fxc /T vs_3_0 /E main /Fc vs.asm vs.hlsl` (and the same with `ps_3_0`); or call
  `D3DXDisassembleShader` on the bytecode. Instructions, operands and modifiers should match line
  for line (fxc's comments and blank lines aside). The constant table part only appears for
  shaders with uniforms; `D3D9_Capture_Edge_Cases`'s depth shaders and the other demos' shaders are
  worth comparing too, and any game with ps_1_x or ps_2_0 shaders. Note any differences in the
  gaps listed above.
- `renderdoccmd test unit "[d3d9]"` passes.
- A shader with uniforms (`float4x4`, an array, a `row_major` matrix, a `bool`, a sampler) shows
  them by name in the constant blocks, with values matching what the application set, and `def`
  constants with their literal values.
- RenderDoc's log has no "Couldn't fully parse shader" warnings for real shaders.

## Overlays (phase 3e)

`d3d9_overlay.cpp`: `RenderOverlay`, `IsRenderOutput` and `GetPassEvents`. Each overlay means the
same and uses the same colours as D3D11's (`d3d11_overlay.cpp`).

How it works:
- The overlay texture is an A8R8G8B8 render target texture created through the wrapped device, so
  it has a ResourceId and `GetTexture`, `GetDisplaySource`, `PickPixel` and `GetTextureData` treat
  it like any other texture. It has the viewed target's size and mip count, and is a cube texture
  when the target is a cube face, so it lines up with the subresource the texture viewer shows.
  It's recreated when those change, and released at shutdown or when the device stops working
  (`FatalErrorCheck`). Every subresource is cleared to transparent before each overlay, and pick
  pixel's decoded copy of it is dropped.
- `IsRenderOutput` (which was always false, so no overlay was ever asked for) is true for the
  textures bound as render targets or the depth stencil at the event. `GetPassEvents` returned
  only the event; it's now D3D11's: the draws before the event back to the last clear, or to
  where the targets change.
- The replay controller calls `RenderOverlay` with the frame replayed up to the event without its
  draw, and replays the draw after it (as for D3D11). The draw overlays save the state
  (`SaveReplayDrawState`), bind the overlay as render target 0 (1-3 unbound) with the
  application's depth stencil, and replay the draw (`eReplay_OnlyDraw`) once or twice with some
  render states changed. Every pass has ZWRITEENABLE FALSE, a stencil write mask of 0 and KEEP
  stencil ops, so the depth stencil isn't touched and every test sees what the draw saw. Fog and
  sRGB writes are off. Then the state is restored, so the controller's replay of the draw does
  what it did. `DrawPrimitiveUP` and `DrawIndexedPrimitiveUP` replay the same way, from the
  vertices in their chunk.
  - Drawcall and Wireframe draw with a constant colour pixel shader, alpha test and blending off
    and COLORWRITEENABLE 0xF, as on the other APIs.
  - The pass and fail overlays (Depth, Stencil, BackfaceCull, ViewportScissor) keep the
    application's pixel shader (or fixed function pixel processing) and alpha test, so pixels it
    discards (texkill, `clip`) or alpha tests away show as not drawn, and the depth test uses the
    shader's oDepth, which is what the draw does natively. (Added in step 8: until then they
    used the constant colour shader with alpha test off, so those pixels showed as drawn, and
    the depth test used the rasterised depth. Tested in `d3d9_step8_overlays.md`: passed.) The shader's colour can't be replaced, so the
    overlay is cleared to white and the passes draw with ZERO/ZERO blending (BLENDOP ADD) and a
    colour write mask: the "everything" pass clears alpha, the "passing" pass red and green. That
    leaves (1,1,1,1) where nothing was drawn, (1,1,1,0) where the draw failed and (0,0,1,0)
    where it passed. `ResolveMaskPasses` turns that into transparent, red and green with three
    full screen quads that blend with the destination: red = R × (1 − A), green and blue =
    (1 − G or B) × (1 − A) (BLENDOP SUBTRACT), then alpha = 1 − A. On a multisampled target this
    happens per sample before the resolve.
  - Drawcall: (0.8, 0.1, 0.8) over a (0, 0, 0, 0.5) background, solid, with no culling, depth,
    stencil or scissor.
  - Wireframe: D3DFILL_WIREFRAME, no culling, depth or stencil, the application's scissor, in
    (200, 255, 0) over the same colour transparent.
  - Depth: the draw with depth, stencil and culling off in red, then with the application's
    ZENABLE, ZFUNC, depth bias and cull mode (stencil still off) in green. Without a depth
    stencil, or with ZENABLE off, everything passes.
  - Stencil: the same, with depth off and the application's stencil states (two-sided too) in the
    green pass.
  - BackfaceCull: CULL_NONE in red, then the application's cull mode in green.
  - ViewportScissor: the draw without the scissor test in red, then with it in green, then D3D11's
    rectangles alpha blended over them: the viewport filled with (0.2, 0.2, 0.9, 0.4) inside a
    3 pixel (0.1, 0.1, 0.1) border, and, if the scissor test is on, the scissor rect's black and
    white checkered border. They're drawn with a vs_3_0 quad and a ps_3_0 shader reading VPOS.
- D3D9 only links ps_3_0 with vs_3_0, so the constant colour shader is ps_3_0 when the draw's
  vertex shader is vs_3_0 and ps_2_0 otherwise (fixed function, vs_1_1 to vs_2_x).
- Multisampled targets: the depth stencil must match the render target's multisample type, so
  the passes draw into a multisampled A8R8G8B8 render target of the depth stencil's type (or the
  target's, without one), which is resolved into the overlay texture with StretchRect.
- ClearBeforeDraw clears every bound render target to the background colour (all of it: the
  viewport and scissor test are set aside for the Clear) just before the draw. ClearBeforePass
  replays up to the pass's first draw, clears there, and replays the pass's draws and what's
  between them, up to the event without its draw.
  The depth (and stencil) is cleared too when the viewed texture is the depth stencil: to 1.0 for
  LESS and LESSEQUAL, 0.0 for the others, and not at all for EQUAL, NOTEQUAL and ALWAYS, as D3D11
  does. These change the application's targets, as on the other APIs; the replay controller
  replays again when they're turned off. The overlay texture stays transparent.
- At events that aren't draws only the overlay's background is drawn.
- Triangle size (draw and pass): D3D11 works out each triangle's area in a geometry shader, which
  D3D9 doesn't have, so it's done on the CPU from the post-transform vertices (`GetPostVSBuffers`,
  see the mesh output below). For each instance of the draw, or of each draw in the pass, the
  vertices are expanded to a triangle list (strips and fans too, keeping their winding; points and
  lines have no triangles and are left out, as D3D11's geometry shader leaves them out), and each
  vertex gets its triangle's area: D3D11's, after the perspective divide, in pixels of the event's
  viewport. Pretransformed (XYZRHW) vertices are first turned back into the clip space positions
  the viewport maps to them. They're drawn from a dynamic vertex buffer with a vs_3_0 shader that
  passes the position and area through and a ps_3_0 shader that maps the area through D3D11's
  colour ramp (the texture display's `HEATMAP_TRISIZE`). The draw keeps the application's fill
  mode, cull mode, depth bias, scissor test, multisample antialiasing and depth and stencil tests,
  as D3D11 keeps its rasterizer and depth stencil states, with depth and stencil writes off.
  Everything else is the debug draws' state (`D3D9SetDebugDrawState`); the state is saved and
  restored around it as for the other overlays. The pass replays up to its first draw and then
  each draw and what's between them, as ClearBeforePass does, drawing the triangle sizes at each
  draw before replaying it, so each draw's depth test sees the depth buffer as it was. A draw
  without post-transform data (or no positions) is left out. Multisampled targets draw into the
  multisampled render target and are resolved once at the end.
- Quad overdraw (draw and pass) needs UAVs, which D3D9 doesn't have. It returns the overlay texture
  cleared to transparent, with a warning (once), so the target shows as it is. Returning no
  texture, as it did before, left the texture viewer showing the previous overlay.
- At an event between BeginStateBlock and EndStateBlock nothing is drawn and no overlay is
  returned (`SaveReplayDrawState` warns once), as in the texture viewer.

Known gaps:
- Quad overdraw isn't supported (see above).
- The triangle sizes come from the CPU post-transform data, so a draw whose vertex shader the
  interpreter can't run, or a very big draw, shows nothing or takes a while (the mesh output's
  known gaps apply). Positions that differ from the GPU's in the last bits can change which
  pixels on a triangle's edge are covered.
- Highlight drawcall, wireframe and triangle size still show the whole rasterised primitive,
  including what the pixel shader or alpha test leaves out, as on the other APIs.
- In the pass and fail overlays, a pixel the shader or alpha test leaves out shows as not drawn,
  whether or not it would have passed the test the overlay shows. There's no colour for "drawn
  but discarded".
- D3D9 has no depth clip control, so geometry clipped by the near and far planes isn't shown the
  way D3D11 shows it.
- A depth stencil smaller than the target (which D3D9 doesn't allow anyway) is left out, so the
  tests show as passing, with a warning.
- Old hardware that needs a depth stencil of the same bit depth as the render target
  (`CheckDepthStencilMatch`) may refuse the A8R8G8B8 overlay with a 16-bit depth stencil.
- ClearBeforePass replays the frame from the start up to the pass's first draw, on top of the
  controller's replays.

Decisions:
- The depth stencil isn't copied: the controller has already replayed up to the event without the
  draw, and the overlay passes draw with depth and stencil writes off. That's what the draw tests
  against, and nothing has to copy D3D9 depth stencils, which mostly can't be copied or locked.
  (The task's design said to replay without the draw first; the controller already does that,
  and replays the draw afterwards, so the overlay doesn't replay either itself. Replaying the draw
  in the overlay too would apply it twice, which matters for blending and stencil increments.)
- Unlike D3D11, ClearBeforeDraw and ClearBeforePass don't replay the event's draw themselves,
  for the same reason: D3D11 ends up drawing it twice.
- The overlay texture is created through the wrapper (`WrappedD3DDevice9::CreateTexture`) rather
  than registered by hand, so it gets a ResourceId and every existing path (display, pick pixel,
  texture data, save) works without special cases. It isn't added to the resource list.
- It's A8R8G8B8, which every D3D9 GPU renders to and multisamples, rather than D3D11's
  R16G16B16A16_FLOAT. The overlay colours don't need more precision.
- It has the target's mips and is a cube for cube faces, so the subresource the texture viewer
  shows lines up. Volume textures can't be render targets in D3D9.
- Quad overdraw returns a transparent overlay rather than no texture: with no texture the texture
  viewer kept showing the previous overlay, which looked like a working one. There's no API
  property for which overlays are supported.
- The triangle size overlay holds the ramp's colours, not the areas D3D11's holds (an
  R16G16B16A16_FLOAT texture its texture display maps through the ramp). D3D9's texture display
  has no heatmap mode, and the overlay texture is A8R8G8B8, which the ramp's colours fit exactly.
  So picking a pixel of the overlay gives its colour, not the area.
- Each triangle's area is worked out on the CPU and put in a vertex attribute of a non-indexed
  triangle list, rather than with a geometry shader. The ramp is still done in the pixel shader,
  so its rounding is the GPU's, as on D3D11.
- The triangle size draw keeps the application's rasterizer states (fill and cull mode, depth
  bias, scissor test) as well as the depth and stencil tests, because D3D11 does: it changes only
  the shaders, input layout, blend state and targets, and turns off depth and stencil writes.
  User clip planes are off: D3D11's mesh vertex shader doesn't output clip distances.
- The area uses the viewport at each event, where D3D11 takes the viewport of the pass's first
  event for every draw in it.
- `GetPassEvents` and `IsRenderOutput` moved from `d3d9_replay.cpp` to `d3d9_overlay.cpp`, and
  `GetPassEvents` is D3D11's. The mesh viewer's "whole pass" uses it too.
- `InitPostVSBuffers` for a pass read only the last of the pass's draws, with the device at the
  current event, so it cached the current event's inputs for that draw, and the others had no
  data. It now replays to each draw that isn't cached, as D3D11's does. The triangle size pass and
  the mesh viewer's "whole pass" need it.
- The clear before overlays use `Clear` (all bound render targets) with the viewport set to render
  target 0 and the scissor test off, since D3D9's Clear is limited by both.
- The draw is replayed for each overlay pass into our target only, rather than saving and
  restoring the application's targets: the application's targets and depth stencil are never
  written by the passes.
- The viewport and scissor rectangles use VPOS, which is the pixel's integer position in D3D9
  (D3D11's SV_Position is its centre), so 0.5 is added to match D3D11's borders.
- The shaders are HLSL compiled with D3DCompile on first use, like the texture viewer's
  (`D3D9CompileDebugShader` exposes its compile helper). The overlays need shader model 3
  hardware, like the texture viewer.
- The pass and fail overlays get the application's discards and oDepth from blending, rather
  than by patching its shader to output a constant colour (which would need rewriting every
  shader model's output, ps_1_x's r0 included) or by marking passing pixels in the stencil (which
  would need a copy of the depth stencil, as D3D11 makes for oDepth, and D3D9 can't copy depth
  stencils). Blending works for fixed function too, and on multisampled targets. It needs
  BLENDOP SUBTRACT and destination alpha blend factors, which every shader model 3 GPU has.

### Checking the overlays

Capture `D3D9_Overlay_Test` and run `util/test/d3d9_overlay_check.py capture.rdc` like
`d3d9_replay_check.py`. The demo has a new "Triangle Size" marker, so captures made before it
fail those checks: capture it again. The script renders overlays at each of the demo's markers
through a headless ReplayOutput, as the texture viewer does, saves each overlay as
`<capture>_<marker>_<overlay>.png`, and prints PASS or FAIL per check, then the totals. What it
checks (the demo's layout is at the top of `d3d9_overlay_test.cpp`):
- each overlay texture exists, has the target's size, and has the expected colours at known
  pixels: Drawcall magenta inside and dark outside; Wireframe's edge; Depth red where the test
  fails and green where it passes, for a vs_3_0 draw ("Depth Test", ps_3_0 overlay shader) and a
  fixed function `DrawPrimitiveUP` draw that only fails because of its depth bias ("Depth Bias",
  ps_2_0); Stencil green and red; the kept and culled triangles of "Backface Cull"; the
  viewport and scissor colours and borders; and a 4x MSAA target ("MSAA").
- the quad overdraw overlays return a texture that's transparent everywhere.
- triangle size: the ramp's colour for the triangle's area (computed in the script with D3D11's
  formula) at known pixels. "Depth Test": the big quad's colour only where it passes the depth
  test with TriangleSizeDraw, and the setup draw's in the top half too with TriangleSizePass.
  "Viewport Scissor": inside the scissor rect, nothing where it's scissored out or outside the
  viewport. "Triangle Size": a pretransformed triangle strip whose triangles are 10, 24 and 7
  pixels, the ramp's entries 2, 1 and 3; the covered pixels match the Drawcall overlay's (3
  pixels may differ, on edges) and all have ramp colours; TriangleSizePass also has the
  "Depth Test" quad. "MSAA": inside the triangle.
- the target is the same after rendering overlays as before.
- "Alpha Test" (fixed function, alpha test), "Discard" (`clip`) and "Shader Depth" (`oDepth`): the
  Depth overlay at four points, Backface Cull and Stencil at two, and the Depth overlay green on
  exactly the pixels the draw changed in the target (read before and after its event). The old
  overlay code fails these 13 checks (`d3d9_step8_overlays.md`).
- ClearBeforeDraw and ClearBeforePass change the back buffer (to the blue background colour where
  nothing in the draw or pass drew), and turning them off puts it back.

Also check in the UI, at the same events: each overlay in the texture viewer's list shows over the
target as on D3D11 captures; quad overdraw shows the target with no overlay (not the previous
one); triangle size and triangle size (pass) show the ramp's colours (dark purple for the big
triangles; at "Triangle Size", zoomed in, the strip's three triangles in violet, dark purple
and blue), compared with a D3D11 capture if there's one to hand; switching overlays and events
doesn't change the target, the pipeline state or what later events show; Save Texture's "save
overlay instead" writes the overlay; and RenderDoc's log has no errors (one warning for quad
overdraw is expected). If a check fails, the saved PNGs show what was drawn.

## Mesh output (phase 3e)

The mesh viewer's VS Out stage and Python's `GetPostVSData` work for D3D9. D3D9 has no stream
out, so the post-transform vertices are computed on the CPU.

How it works (`d3d9_postvs.cpp`, the comment at its top has more):
- `InitPostVSBuffers` reads what the draw needs from the replay device at the event: the vertex
  declaration (or the one the runtime made for the FVF), the streams' contents, strides and
  frequencies, the indices, and either the vertex shader with its float, integer and boolean
  constants (the shader's `def`/`defi`/`defb` literals override them, as in 3d's reflection) and
  its vertex textures, or the fixed function state. That snapshot is kept per event.
- `GetPostVSBuffers` computes an instance's vertices from it the first time they're asked for,
  and caches them. Programmable vertex shaders run in an interpreter (`d3d9_vs_emulate.cpp`) on
  the program 3d's parser makes; fixed function vertex processing is emulated
  (`d3d9_ffp_vertex.cpp`). Both are portable files with their own state structs, filled from the
  device in `d3d9_postvs.cpp`.
- The results are pseudo buffers (IDs with nothing behind them, like 3c's constants buffers) that
  `GetBufferData` reads: a vertex buffer per instance and, for indexed draws, a 32-bit index
  buffer into it. An indexed draw's unique vertices (index + BaseVertexIndex) are each computed
  once, in sorted order, and the index buffer maps the draw's indices to them. Rows are laid out
  as the mesh viewer expects VS Out columns: the position first, then the rest of the vertex
  shader reflection's output signature in order, each `compCount` floats, packed. An element's
  floats are the register components its mask names, in order (`o1.zw` gives o1.z and o1.w).
- The position is clip space (oPos, or the fixed function projection) and the MeshFormat asks to
  unproject it, with near and far planes estimated as D3D11 does. Pretransformed (XYZRHW)
  vertices are output as they were given (`POSITIONT`, still the position system value), with
  `unproject` false, like any other non-projected data.
- Fixed function vertex processing has no reflection, so the pipeline state's vertex shader
  `reflection` at a fixed function draw is one made up from its outputs (its `resourceId` stays
  null, so the D3D9 panel still says fixed function, and View/Save stay disabled): `POSITION`
  (`POSITIONT` for pretransformed vertices), `COLOR0`, `COLOR1`, `TEXCOORDn` for each texture
  stage that has a coordinate (its size is the input's, 3 for generated ones, 2 for sphere maps,
  or the `D3DTTFF_COUNTn` count), `FOG` with vertex fog, `PSIZE` for point lists or vertices with
  a size. The input signature lists the declaration's elements. The replay controller and the mesh
  viewer take the VS Out columns from the reflection, so this is how they see them.
- `DrawPrimitiveUP` and `DrawIndexedPrimitiveUP`: their data is only in the chunk and the runtime
  unbinds stream 0 (and the indices) after them, so the device keeps a copy of each one's vertices
  and indices at load (`WrappedD3DDevice9::GetUserPrimitives`). Post-transform data reads that,
  and the pipeline state presents it as two pseudo buffers listed as resources,
  "DrawPrimitiveUP vertices" and "DrawIndexedPrimitiveUP indices", holding the data of the event
  the pipeline state is at. So VS In works for them too.
- `PickVertex` runs on the CPU with the same tests as D3D11's picking compute shader: a ray cast
  against triangles (unprojected through the guessed projection for VS Out), the vertex of the hit
  triangle closest to the hit, or for points and lines the closest vertex within 35 pixels.
- `RenderMesh` draws VS Out like VS In: the positions are read from the pseudo buffers through
  `GetBufferData`, and its existing unproject path handles the rest.
- Caching: the snapshots and results stay until `ClearReplayCache`, not cleared by every replay
  as the texture caches are: a draw's post-transform data can't change.

The interpreter covers every vs_1_1 to vs_3_0 instruction: arithmetic, `lit`/`dst`/`exp`/`log`/
`expp`/`logp`/`frc`/`sincos`/`nrm`/`pow`/`crs`/`sgn`/`lrp`, the `m4x4` family, `if`/`ifc`/`else`,
`loop` (with `aL`) and `rep`, `break`/`breakc`/`breakp`, `call`/`callnz`/`ret`/`label`, `setp` and
predicated instructions, relative addressing by `a0` and `aL` on constants, inputs and vs_3_0
outputs, source and destination modifiers, and `texldl`.

Known gaps:
- `texldl` filters as hardware vertex processing was measured to (see "texldl filtering"),
  within a 256th or two of the texel range: the GPU's arithmetic isn't reproduced exactly.
  Software vertex processing filters differently, which isn't emulated. Before step 8 it always
  point sampled, and cube maps picked the x face when two axes were as long. The texture is
  decoded with phase 3b's `GetDecoded`, so it works for the formats that can display.
- Shaders run at full fp32 precision; partial precision hints are ignored, except where the
  documentation defines a reduced result (`expp`, `logp`). Transcendentals use the C library, so
  results can differ from a GPU's in the last bits.
- Stream source frequencies only apply to indexed draws (hardware instancing). The divider mode
  of non-indexed draws with software vertex processing isn't used.
- Fixed function: N-patches, `D3DRS_CLIPPLANEENABLE` (user clip planes don't change vertices),
  `D3DDECLMETHOD` other than default, displacement mapping, and more than 8 enabled lights aren't
  handled. Vertex blending uses the world matrices `D3DTS_WORLDMATRIX(0-255)`.
- A shader the interpreter can't run (malformed, or a pixel shader instruction) gives no VS Out
  data, with the reason in the MeshFormat's `status` and the log.
- Big draws with long shaders are slow, as each vertex is interpreted. Results are cached.
- (Fixed in step 8: a vs_3_0 shader that packs two semantics into one `o#` register showed only
  one of them. See "Packed vs_3_0 outputs".)
- The made up fixed function reflections are kept until the replay closes (the replay controller
  holds pointers to them), one per distinct output layout.

### Stepping the interpreter

Step 5.1 got the interpreter ready for shader debugging (step 5.2 on). Nothing visible changed.

- A `VSThread` (`d3d9_vs_emulate.h`) is one vertex's run. `Start` sets it up with the inputs,
  constants and textures, then `Step` runs one instruction, or `Run` runs to the end.
  - Between steps, `Registers()` has the temporaries, `a0`, `p0`, the loop stack (with `aL`), the
    call stack (each frame's `call` instruction and label) and the outputs.
  - `NextInstruction()` is the instruction that runs next.
- `Step(&changes)` appends a `VSRegisterChange` for each register the instruction wrote, with
  what it held before, and the new value is in `Registers()`. That's what a debugger's
  `ShaderVariableChange` needs.
  - `a0` and `p0` are recorded as integers.
  - `aL` is recorded when a `loop` starts, steps or ends, and not for `rep`.
  - A predicated write whose components are all switched off records nothing.
- A failed instruction (for example, calls nested too deeply) ends the thread with the error, and
  changes nothing. `NextInstruction()` stays on it.
- `VSEmulator::Execute`, which VS Out runs for every vertex, is now `Start` and `Run`. The loop is
  a template on whether it records and whether it stops after one instruction. So the run to the
  end has nothing for stepping in its loop, and keeps the instruction pointer in a local as
  before.
- `Disassemble` and `ShaderInfo::GetDisassembly` can return the line (from 1) each instruction is
  on, which is what a trace's `instInfo[].lineInfo.disassemblyLine` needs. `GetDisassembly`'s
  lines count the constant table comment above the instructions.

Speed: an A/B benchmark ran the old `Execute` and the new one in the same binary, on 200,000
vertices of a 16-instruction vs_2_0 shader (`m4x4`, `m3x3`, `nrm`, and a `loop` of 4 or 64 lights
with relative addressing on `aL`).
- In Release, the new one is about 5% faster: 168-171 ms against 177-181 ms with 4 lights, and
  1754-1762 ms against 1844 ms with 64.
- In Development, which compiles with `/Od`, it's about 4% slower (813-826 ms against
  780-787 ms). There nothing is inlined, so this counts the extra calls per vertex (`Start`,
  `Run`, the loop).
- The hidden `[d3d9bench]` unit test times `RunPostVS` on that shader:
  `renderdoccmd test unit "[d3d9bench]"`. In Development, built and run back to back, it took
  978-983 ms before this change and 1042-1043 ms after, about 6% slower.
- Release has no unit tests, so `globalconfig.h` was changed for that build only, and not
  committed.

### Debugging vertex shaders

Steps 5.2 (`d3d9_step5_2_debug_vertex.md`) and 5.3 (`d3d9_step5_3_names_flow.md`): "Debug this
Vertex" in the mesh viewer, and `DebugVertex` in Python.

- **Where the vertex comes from.** `DebugVertex` (`d3d9_shaderdebug.cpp`) uses VS Out's snapshot
  of the draw (`InitPostVSBuffers`, the `PostVSEvent` in `d3d9_postvs.h`): the same streams,
  constants with the shader's literals applied, and decoded vertex textures. The vertex's inputs
  are fetched as `RunPostVS` fetches them (`BindVSInputs`, `FetchVSInputs`), and it runs in the
  same interpreter. So a debugged vertex ends with VS Out's values exactly, and VS Out is checked
  against the GPU by `D3D9_Mesh_Output`.
  - The vertex is found from the mesh viewer's IDX column, as D3D11 does: an indexed draw's index
    with the base vertex added, or a non-indexed draw's vertex counted from its first. The
    instance is clamped to the draw's.
  - The debugger keeps the snapshot alive, so clearing the replay cache doesn't pull it away.
- **The trace** (`D3D9Emu::VSDebugger`, `d3d9_vs_debug.cpp`, portable and unit tested):
  - `inputs`: the `v#` registers the input signature uses, with a source variable per signature
    element named by its semantic (TEXCOORD1), and since 5.7 one per register under "Registers"
    (`Registers.v0`), so the disassembly's names resolve in watches.
  - `constantBlocks`: one per reflection block (`c#`, `i#`, `b#`), with a member for each register
    the shader can read: those the constant table allocates, and the reflection's other variables'
    (literals, registers read that the table doesn't describe). The viewer's constants list shows
    the source variables on them (5.3):
    - each scalar, vector and matrix in the constant table by its HLSL name, struct members and
      array elements spelled out (`lights[1].dir`), on the registers the compiler allocated it
      (`registerCount`, from the table itself). Matrices are row_major or column_major as declared
      (a register per row or column), and in the boolean set every component is a register. A
      constant the compiler allocated only part of is cut to that part: a column_major float4x4
      given two registers is shown as the float4x2 the shader reads, and array elements or struct
      members with no register aren't shown. The registers are the table's, checked against
      D3DX9_43 for the compiled tables in `d3d9_ctab_test_data.h`.
    - those registers again by register under "Registers" (`Registers.c4`). The viewer finds a name
      clicked or hovered in the disassembly (`c4`) among the children of top-level entries, so the
      disassembly's register names still resolve (checked with watches in the UI).
    - the shader's `def`, `defi` and `defb` registers under "Literals" (`Literals.c16`), so they're
      told apart from what the application set.
    - any other register by its name in the disassembly (`c12`), as in 5.2.
    - the block itself, so the viewer doesn't list its raw registers again.
  - The first state lists every register the shader can change, found from the instructions:
    the temporaries, `a0` (4 integers), `aL` (1 integer), `p0` (4 booleans), and the outputs:
    `oPos`, `oFog` and `oPts` (1 column each), `oD#` and `oT#`, or vs_3_0's `o#` (all 12 if an
    output is indexed by `aL`). A register that changes without being listed would appear with
    nothing before, but none is expected.
  - Each later state is one instruction, with each register it changed, before and after.
    Declarations (`dcl`, `def`, `defi`, `defb`) run with the instruction before them, so stepping
    never stops on one. The last state points at the last instruction run, since there's nothing
    after the end to point at. `ContinueDebug` gives 100 steps at a time.
  - Each state's call stack (5.3): "main", then the label of each subroutine the next instruction
    is in, oldest first (`main`, `l1`, `l3`), from the interpreter's call frames. The viewer shows
    it in its Callstack panel.
  - Each state's flags (5.3): `SampleLoadGather` when its instruction was a `texldl`, and
    `GeneratedNanOrInf` when it wrote a NaN or infinity to a component of its destination's write
    mask, as D3D11 does: an instruction that carries an infinity on (`mul r0.z, r0.z, c16.x`) is
    flagged as well as the one that made it. The viewer's "Run to Sample" and "Run to NaN/Inf"
    stop on them.
  - A source variable per output signature element, on its register's components (two elements
    can share a vs_3_0 register).
  - `readOnlyResources` and `samplers`: the vertex texture samplers.
  - `instInfo`: each instruction's line in the disassembly the viewer shows (5.1's line map).
- **What can be debugged.** Each vertex shader's reflection says it can be debugged if the
  interpreter accepts it (`AddShader`, `d3d9_shaders.cpp`), or why not. Pixel shaders say so too
  since 5.7 ("Debugging pixel shaders" below), and fixed function vertex processing's made-up
  reflection says it isn't a shader. `shaderDebugging` is on in the API properties.
  `DebugVertex` on a fixed function draw logs why and returns a trace with no debugger.
- **The pipeline state's shader model** names 2_x shaders `vs_2_x` and `ps_2_x`, as the
  disassembly does. It said `vs_2_1` before, which the zoo test found.
- **Matrix instructions in the reflection.** `m4x4 oPos, v0, c0` reads c0-c3, but a shader without
  a constant table listed only `c0` among its constants, in the constant viewer and so in the
  debugger. The reflection now counts a register per row of `m4x4`, `m4x3`, `m3x4`, `m3x3` and
  `m3x2`'s second source (unit tested, and checked by the zoo test). Found in the UI screenshots.

- **Constant values that looked like bindings (qrenderdoc).** The viewer read the value of every
  constant a source variable points at as a binding (category, index, array element), and showed
  the bound constant block's resource instead if it matched one, or skipped the component if it
  looked like a direct access (w = 1). A TRUE boolean register is (1, 0, 0, 0), which reads as
  "constant block 0", so every true `b#` showed as "VS float constants (c#)", in 5.2 too; an
  integer register like a one-pass loop's (1, 0, 1, 0) would as well. `ShaderViewer.cpp` now does
  that only for a reference to a whole constant block or an element of an array of them. Found in
  the 5.3 UI screenshots (`03a_calls_before_constant_fix.png` before, `03_calls_callstack.png`
  after); it can't be checked by the automated tests, which don't run the UI. Other APIs' UI
  wasn't rechecked; only a value inside a block is shown differently.

Not covered: an instruction that fails in the interpreter (calls nested too deeply, too many
instructions run) ends the trace on that instruction, with the reason only in the log (a warning).
A literal register the constant table also names shows under the table's name, not "Literals".
The watch window labels every matrix "(row_major)", whichever it is: qrenderdoc does that for every
API, since it keeps values row by row.

### Packed vs_3_0 outputs

A vs_3_0 shader can declare two or more semantics in one output register, each with its own
components: `dcl_texcoord0 o1.xy` and `dcl_texcoord1 o1.zw`. fxc doesn't do this (it gives each
semantic a register of its own), but hand-written assembly and other compilers can, and a ps_3_0
shader can do the same with its inputs. Since step 8 the reflection has an element for each
declaration (see "Shaders"), and VS Out shows each one with the components its mask names.

What the GPU does with them was measured natively on the RTX 4070 Ti, with a probe that draws a
point with vertex and pixel shaders declared in different ways and reads back what the pixel
shader received (`d3d9_step8_packed_outputs/probe`). It depends on how the vertex shader is run:
- **Hardware vertex processing:** each output register reaches the pixel shader under the *last*
  semantic declared in it, all four components, in place. The other semantics in the register
  don't reach the pixel shader (it reads 0, or 1 for a colour). Input registers work the same way:
  the last semantic declared in a `v#` gets the vertex shader's register of that semantic. So a
  pixel shader declared like the vertex shader gets every semantic in the right components, but
  one that declares them differently (TEXCOORD0 in a register of its own, say) doesn't.
- **Software vertex processing** (the runtime runs the vertex shader): each semantic reaches the
  pixel shader separately, as the register's components from x up to the last one its mask has,
  in place, then (0, 0, 0, 1). A pixel shader that reads a semantic in the components the vertex
  shader declared it in gets it, however its other inputs are declared, except that one
  declaring TEXCOORD1 in `v0.xy` and TEXCOORD0 in `v0.zw` read 0 for both, whatever the vertex
  shader did.

Both give a pixel shader declared like the vertex shader each semantic in the components it was
declared in, so that's what VS Out shows, and what the test compares against. How a mismatched
pixel shader's inputs link isn't emulated anywhere: nothing in the replay needs it yet, though
shader debugging (step 5) would. Only an RTX 4070 Ti on Windows 11 was measured.

### texldl filtering

Since step 8 `texldl` uses the sampler's filters (`VSTexture::SampleLevel` in
`d3d9_vs_emulate.cpp`). Before, it always point sampled. What it does was measured natively, with
a probe that samples vertex textures with 105 combinations of filters, address modes, LODs, mip
levels, texture types and formats and reads back what `texldl` returned (`d3d9_step8_texldl_filtering/probe`). On
the RTX 4070 Ti, with hardware vertex processing:
- **The LOD** is the coordinate's w plus `D3DSAMP_MIPMAPLODBIAS`, with 8 bits of fraction,
  rounded down (a LOD of 1/512 is 0).
- **Which filter:** the LOD is clamped to `D3DSAMP_MAXMIPLEVEL` and the last level, and
  `MAGFILTER` applies when that's 0 or less, `MINFILTER` above. Anisotropic filters linearly
  (`texldl` has no derivatives).
- **Which level:** with `MIPFILTER` NONE it's level 0, whatever `MAXMIPLEVEL` is, though
  `MAXMIPLEVEL` still picks the filter above. POINT takes the nearest level to the clamped LOD,
  LINEAR blends the two either side by the LOD's fraction.
- **Linear filtering** blends 2, 4 or 8 texels, texel centres at half texels, each axis
  addressed on its own (so `BORDER` blends in the border colour, and `WRAP` the far edge). The
  weights keep 8 bits, rounded to the nearest.
- **Cube maps** take the face of the longest axis, z first, then y, then x when two are as long,
  and clamp at the face's edges: there's no filtering across faces.
- **`D3DSAMP_SRGBTEXTURE`** converts the colour channels to linear before filtering. Only formats
  with up to 8 bits per channel are converted; the others weren't tried.

The GPU doesn't filter exactly as that says: its weights vary by a 256th or two depending on the
other coordinates, so it isn't reproduced bit for bit. Against all of the probe's samples the
model is within 0.0073 of each channel's range (1/128 is 0.0078), and the demo's C++ reference
within 0.0037 of the GPU.

Software vertex processing (the runtime runs the vertex shader and samples on the CPU) filters
differently: 5-bit weights, its own rounding of the LOD, and different cube faces at ties and
edges. RenderDoc emulates the hardware path only.

A managed vertex texture with `SetLOD(L)` is sampled from level L on, as if L were level 0 (see
"Replay device and SetLOD"), which `D3D9_Texture_LOD` checks.

Tested in `d3d9_step8_texldl_filtering.md`, with a new `D3D9_Mesh_Output` draw that samples a 2D,
a cube, a volume and an sRGB vertex texture: passed. Not tried: other GPUs, sRGB formats other
than A8R8G8B8, 1D and block compressed vertex textures, and games.

Tested in `d3d9_step8_packed_outputs.md` with the "vs_3_0 packed outputs" draw of
`D3D9_Mesh_Output`: passed, against C++ and the GPU, x64 and x86. Not tried with a real game.

### Decisions

- Post-transform data is computed on the CPU rather than with ProcessVertices or by running the
  draw on the GPU: D3D9 has no stream out, ProcessVertices only works on software vertex
  processing devices, gives screen space and can't do vs_3_0 instancing, and the CPU path can be
  unit tested.
- Scalar instructions (`rcp`, `rsq`, `exp`, `log`, `expp`, `logp`, `pow`, `sincos`) read the w of
  the swizzled source. SM2 and later require a replicate swizzle, so it only matters for vs_1_1,
  where the documentation says w is used when no component is given.
- `log` and `logp` of 0 give -FLT_MAX (the documentation's MINUS_MAX), `rcp`/`rsq` of 0 +inf, of 1
  exactly 1. `nrm` of a zero vector gives 0 instead of NaN (the documentation scales by FLT_MAX).
- vs_2_0's partial precision `expp`/`logp` are cut like vs_1_1's z (low 8 mantissa bits cleared).
- mova rounds to nearest with floor(x + 0.5); vs_1_1's `mov a0` uses floor. a0 is clamped to
  +-65536 before converting, and NaN becomes 0.
- Out of range reads (relatively addressed constants, inputs, unbound vertex samplers) give 0 (or
  (0, 0, 0, 1) for samplers and missing vertex elements, as the input assembler fills them).
  Out of range writes are dropped.
- Unwritten output components are 0.
- An instruction budget of 2^20 per vertex and a call depth of 16 stop runaway shaders, which then
  report an error instead of data.
- The fixed function pipeline's direction to the viewer without D3DRS_LOCALVIEWER is (0, 0, -1)
  in camera space (the camera looks down +z, and Wine does the same). The documentation writes
  (0, 0, 1), but ProcessVertices agrees with (0, 0, -1): the phase 3e test's camera space
  reflection vectors matched it. It's one constant, `NonLocalViewer` in `d3d9_ffp_vertex.cpp`.
- With no pixel shader, only the texture stages before the first one whose D3DTSS_COLOROP is
  D3DTOP_DISABLE output a texture coordinate. ProcessVertices does this (the phase 3e test showed
  no coordinates for disabled stages that had texgen set), and so does Wine. With a pixel shader,
  every stage can.
- Sphere map coordinates are r / (2 |r - (0, 0, 1)|) + 0.5 with r the reflection vector, which
  is n.xy / 2 + 0.5 without the local viewer. ProcessVertices gave exactly that in the phase 3e
  retest. Wine adds (0, 0, 1) instead, as OpenGL does with its camera looking down -z. With the
  local viewer it's the same formula, which isn't tested.
- Specular is only added where N.L > 0, and only with D3DRS_SPECULARENABLE (COLOR1 is (0, 0, 0)
  otherwise). COLOR1's alpha is the specular source's alpha when lit, the vertex's otherwise. Fog
  is its own `FOG` output, not COLOR1's alpha.
- Texture coordinates get a 1 after their last component before the texture transform (so a 2D
  coordinate's translation is the matrix's third row), as Wine does. `D3DTTFF_PROJECTED` doesn't
  change the vertex's output: the divide happens per pixel.
- Without normals, lighting uses a zero normal (only ambient and emissive light the vertex).
  Missing diffuse is white, missing specular black.
- Vertex fog uses camera space |z|, or the distance with D3DRS_RANGEFOGENABLE.
- `PSIZE` is output for point lists and for vertices that have a size.
- The spot light factor isn't clamped to 1 inside the inner cone (cos of the angle to the spot
  direction above cos(Theta / 2)), although the documentation says it's 1 there. The falloff
  formula keeps applying, so it's above 1 towards the axis. ProcessVertices and the GPU (an
  RTX 4070 Ti, in the phase 3e retest) both do this: the vertex inside the inner cone came out
  about 1.13 times brighter in both.
- Blend indices in D3DCOLOR or UBYTE4N elements are scaled back by 255.
- The pretransformed position keeps the system value Position, so the mesh viewer still finds it,
  but its semantic is POSITIONT and the MeshFormat doesn't unproject it.
- Post-transform vertex buffers are one pseudo buffer per instance, computed on demand, rather
  than all instances in one buffer like D3D11, since computing every instance up front on the
  CPU can be slow.
- The DrawPrimitiveUP pseudo buffers hold the data of the event the pipeline state is at (like
  the constants buffers), so there are only two resources rather than two per draw.
- `PickVertex` doesn't divide by w for data that isn't unprojected, as D3D11's and Vulkan's
  picking shaders don't.

### Testing the mesh output

Unit tests: `util/test/d3d9_shader_unit_tests.sh` builds and runs the `[d3d9]` tests, now
including `[vsemu]` (the interpreter per opcode, flow control, relative addressing, texldl and its filtering,
vertex fetch, whole draws, and stepping: every interpreter test also steps its shader and checks
that each step's changes account for everything that changed and that it ends as `Execute` does) and `[ffp]` (transforms, blending, each light type, material sources,
texgen, texture transforms, fog, point size, the output signature), and `[vsdebug]` (5.2's
debugger: the trace's registers, names, types and source variables, declarations skipped, steps
that undo back to nothing, outputs equal to `Execute`'s, a failure ending the trace; since 5.3 the
compiled constant tables' names on exactly the registers D3DX9_43 says each leaf is allocated,
literals and register aliases, call stacks through `rep` and nested calls, and the sample and
NaN/Inf flags). They passed
on Linux with AddressSanitizer and UBSan in phase 3e; the stepping and debugger checks have only
run on Windows. On Windows: `renderdoccmd test unit "[d3d9]"`.

On Windows, with `D3D9_Mesh_Output` (in the demos project):
The `D3D9_Mesh_Output` test does steps 1 and 2.

1. Run it natively once: before drawing it writes `D3D9_Mesh_Output_reference.txt` in its tmp
   folder (`util\test\tmp\D3D9_Mesh_Output`, or `<dir>\D3D9_Mesh_Output` with `--tmp <dir>`;
   `_reference_rdoc.txt` under RenderDoc), and logs where. Its references come
   from `ProcessVertices` on a second, software vertex processing device for the fixed function,
   vs_1_1 and vs_2_0 draws (screen space), and from C++ for pretransformed vertices, vs_3_0 with
   texldl, texldl filtering, instancing and packed outputs (clip space). The packed outputs and
   texldl filtering draws also have `hw` rows read back from the GPU into a float render target,
   through a pixel shader that declares its inputs as the vertex shader declares its outputs;
   `d3d9_mesh_check.py` compares VS Out with them as floats (within 0.01 for texldl filtering,
   which also has to match its C++ reference). Check its log for "Couldn't" or "ProcessVertices failed"
   warnings: a draw whose reference failed isn't checked, and counts as a failure.
2. Capture a frame and run
   `python util\test\d3d9_mesh_check.py capture.rdc path\to\D3D9_Mesh_Output_reference.txt`
   (set up as for `d3d9_replay_check.py`). It prints PASS or FAIL per draw (with the first
   mismatches), the VS In and VS Out vertex counts, and checks VS In of the DrawPrimitiveUP draws.
   Every draw should pass.
3. In the UI, at each draw: the mesh viewer's VS Out tab shows columns matching the shader's
   outputs (or the fixed function ones), the preview shows the transformed mesh in the guessed
   frustum, and picking a vertex in the preview selects a row. The DrawPrimitiveUP draws show VS
   In data now. The Pipeline State panel still says "Fixed function vertex processing" for the
   fixed function draws.
4. Things to watch for, which the decisions above flag as unverified: specular and reflection
   vectors without the local viewer ("FFP directional light", "FFP texgen and fog"), sphere maps,
   texture transforms on 2D coordinates, vs_1_1's `expp`/`logp` precision, and whether
   ProcessVertices writes the vertex fog to specular alpha. If a fixed function draw fails only in
   one of those outputs, the decision is probably wrong; say which values came out. The indexed
   vertex blending draw only exists if the GPU supports indexed blending with hardware vertex
   processing (`MaxVertexBlendMatrixIndex` >= 7).

### Phase 3e test results

From `d3d9_phase3e_test.md`. The UI (VS Out columns, the preview, vertex picking) works, and these
draws matched: FFP transform, the pretransformed ones, directional and point lights, vertex
blending, both DrawPrimitiveUP draws' VS In, and vs_3_0 instancing. What failed, and what changed:
- vs_2_0 flow control, vs_2_0 DrawPrimitiveUP and vs_3_0 loops and texldl: their shaders didn't
  compile (X4509 on `int count : register(i0)`), so the draws ran without a shader. The loop
  counter was used in arithmetic, which neither aL nor a rep counter can do, so fxc wanted a float
  copy of `count` too. The shaders now only count with it. The demo also leaves out a draw whose
  shader doesn't compile, with an error, instead of drawing it with fixed function.
- vs_1_1: the hand assembled tokens were rejected by CreateVertexShader. `expp`, `logp`, `lit`
  and `dst` now write temporaries that are moved to the outputs, and an instruction separates
  writing a0 from reading it. If it's still rejected, the demo logs the first instruction the
  runtime rejects, by trying the shader cut short at each instruction.
- FFP spot light: one vertex, inside the inner cone, differed: ProcessVertices doesn't clamp the
  spot factor to 1 there. Which one the GPU does is what matters, so the demo now also draws each
  vertex of the lit draws on its own, as a 1x1 point, and reads back its diffuse colour, diffuse
  alpha and specular colour (the `hw` lines in the reference). The check compares ours with those,
  and only notes where ProcessVertices differs from the GPU.
- FFP texgen and fog: ProcessVertices gave no coordinates for stages 1-4, which were disabled.
  RenderDoc now does the same (see the decisions above), and the demo enables stages 1-4 so their
  coordinates are tested.
- FFP point size: ProcessVertices doesn't write the point size. The demo now measures each point's
  size as the GPU draws it, and its sizes are between the clamps (about 8 to 16, clamped to 9 and
  14) instead of all at the maximum.

The retest (`d3d9_phase3e_retest.md`) passed the overlays, the GPU readback of the spot light and
point sizes, and the texgen stages other than the sphere map. What failed, and what changed:
- vs_1_1 was rejected at `mov oFog, v2.z`, with the .x write mask. It now has the full mask, as
  fxc writes oFog.
- vs_2_0 flow control and vs_3_0 loops still didn't compile: fxc rejects a loop over
  `int count : register(i0)` however it's used. The loops now have a literal count, and the demo
  removes the `defi` fxc writes for it, so the count still comes from SetVertexShaderConstantI
  (the same 3 and 5). It warns if there's no `defi i0` to remove.
- The vertex blending draws' 1x1 readback points were 9x9: the "FFP point size" case's
  D3DRS_POINTSIZE_MIN was never reset. Every case now starts with the default point size states.
- FFP spot light: the GPU doesn't clamp the spot factor either, so RenderDoc no longer does (see
  the decisions above).
- FFP texgen and fog: the sphere map used Wine's |r + (0, 0, 1)|; it's |r - (0, 0, 1)| now.
- The mesh viewer showed a GS/DS Output table and GS/DS Out preview tab. They're hidden for D3D9
  captures (and come back for other APIs).

Retest 2 (`d3d9_phase3e_retest2.md`, of 493802b34) passed everything except the Event Browser
rows: the demo log is clean, `d3d9_mesh_check.py` passes all 18 checks, the GS/DS table and tab
are hidden for D3D9 and back for D3D11, the unit tests pass, and the overlay and replay checks
match the previous round. The rows are covered under "Event Browser rows" above, and retest 3
(`d3d9_phase3e_retest3.md`, of e409786bd) passed all of them. Retest 4 (of 22ba5031c) checked
the icon sizes and failed on the 9 pixel icon and the resource cells' underline and hover area,
both fixed in c1049db4f, which retest 5 passed.

## Debugging pixel shaders

Steps 5.7 (`d3d9_step5_7_debug_pixel.md`), 5.8 (`d3d9_step5_8_gpu_sampling.md`) and 5.10
(`d3d9_step5_10_which_fragment.md`): `DebugPixel`
(`d3d9_shaderdebug.cpp`), which the texture viewer's Debug button and Python call, for ps_2_0 to
ps_3_0 shaders. ps_1_x (5.9) says why not yet, in its reflection's debug status, which the UI
shows. Like D3D11's, the pixel's inputs come from the GPU and the shader runs on the CPU, a 2x2 quad
at a time (the interpreter below), with its lookups and transcendentals made on the GPU.

- **Reading the inputs back.** D3D9 has no UAVs, so the event is drawn again with generated pixel
  shaders that write the inputs to A32B32G32R32F render targets of our own, the size of the draw's
  first target, four values a draw (`BuildInputReadback`, `d3d9_ps_debug.cpp`, portable and unit
  tested by running the generated shaders through the interpreter). Since 5.10 that's the
  original shader with the reading appended, where it can be ("Which fragment" below):
  - ps_3_0 originals get a ps_3_0 shader with the original's own input declarations (semantics,
    masks, `_centroid`), so the rasterizer interpolates them the same way. vFace is read with
    `cmp` (+1 or -1), since it can only be a condition; vPos is the pixel's position (5.4).
  - ps_2_0 and ps_2_x originals get a ps_2_x shader with their `t#` and `v#` declarations
    (ps_2_0 has no `dsx`). ps_1_x's are built the same way from the `t#` and `v#` it reads, ready
    for 5.9.
  - Components not declared are 0.
  - The draw is replayed up to the event without its draw, so depth and stencil are what it tests
    against. When the draw writes depth or stencil, each readback draw draws to a copy of the
    depth stencil as it was (StretchRect, outside the scene), with the draw's own depth and
    stencil state, so its fragments test against each other as they did (5.10). Otherwise, or
    when it can't be copied (a warning says so), the readback draws leave them alone (no depth or
    stencil writes). Blending, fog and sRGB writes are off, and a replacement's alpha test;
    everything else is the draw's. The scissor rect is the pixel alone, which has to be inside the
    draw's own. An occlusion query on the first draw says whether the draw writes the pixel; if
    not, there's nothing to debug (a trace without a debugger, and a warning in the log). The
    device's state is put back afterwards, and the render targets it doesn't have unbound.
  - Each value goes through StretchRect into a 1x1 target and GetRenderTargetData.
- **The quad's other pixels.** `dsx` is the quad's top row's difference and `dsy` its left
  column's (5.4), so the top left, top right and bottom left pixels' inputs are what the
  interpreter's derivatives come from (`QuadInputs`), and what a lookup's derivatives come from:
  - ps_3_0's readback reads them in the pixel itself: with `cmp` on vPos's parity it keeps the
    input in one pixel and 0 in the other, so `dsx`/`dsy` of that is the input there, exactly
    (signs of zero included).
  - ps_2_x has no vPos. Its readback also reads each input's `dsx` and `dsy`, and is drawn again at
    each of the quad's other pixels (outside the draw's scissor rect too, as helpers are). A
    neighbour's values are taken when its derivatives are the pixel's bit for bit, which means the
    same primitive covered it. Otherwise they're worked out from the pixel's value and
    derivatives: exactly from the top row and left column (subtracting values within a factor of
    two of each other is exact), but from the bottom right, with perspective, only nearly.
  - A GPU without ps_2_x gradient instructions would give ps_2_0 readbacks without derivatives,
    and all four pixels the debugged pixel's inputs (a warning in the log). Not tested: this GPU
    has them.
- **The trace** (`D3D9Emu::PSDebugger`, `d3d9_ps_debug.cpp`, portable and unit tested) shares its
  stepping, constants, samplers and disassembly lines with the vertex debugger (`StepDebugger`,
  `d3d9_vs_debug.h`):
  - `inputs`: the input registers the input signature uses, as the pixel got them: `v#`, `t#`,
    `vPos` (2 components) and `vFace` (1). ps_1_1 to ps_1_3's texture coordinates are
    `texcoord#`, since their `t#` are registers the texture instructions write. A source variable
    per signature element (`TEXCOORD`, `COLOR1`, `VFACE`), and one per input register under
    "Registers" (`Registers.vFace`), since the viewer lists the inputs only by their semantics: a
    watch or a hover on the disassembly's `vFace` or `v0` found nothing before (the 5.7 UI
    screenshots). Vertex shader inputs get them too.
  - The first state lists the registers the shader can change: `r#`, ps_1_1 to ps_1_3's `t#`,
    `aL`, `p0`, `oC#` and `oDepth` (1 column). ps_1_x's `r0` reaches `oC0` at the end, as the last
    step's change.
  - A source variable per output signature element, on `oC#` or `oDepth`.
  - Steps, call stacks and flags as for vertex shaders; `SampleLoadGather` on the steps that ran a
    lookup.
- **Lookups and transcendentals on the GPU** (5.8). The interpreter asks for them through its
  callbacks (`PSCallbacks`), which `DebugPixel` answers on the GPU while the replay is still at the
  event, before putting the device's state back:
  - The quad runs through the interpreter once there, with `GPULookups` (`d3d9_shaderdebug.cpp`)
    behind a `PSLookupCache` (`d3d9_ps_debug.cpp`), which keeps every answer by what was asked
    (the bits of the coordinates, sampler, kind and type; the operation and its operands). The
    debugger then steps the same quad from the cache alone: the UI asks for the steps later,
    wherever the replay is by then, and the cache gives the same answers. A request it hasn't
    seen fails (0, or the C library for a transcendental); a lookup that fails on the GPU fails
    the debugging, with its reason.
  - `texld`, `texldp` and `texldb` (and ps_1_x's lookups, for 5.9): the interpreter gives the
    coordinate in each pixel of the quad (`PSSample::quad`, `texldp`'s before the divide).
    `BuildSampleShader` makes a ps_3_0 shader that picks each pixel's coordinate by vPos from
    c0-c3 (`mov` and `cmp`, which move values as they are) and looks it up with the same
    instruction, from the same sampler, declared as the shader declares it. It's drawn into a 2x2
    A32B32G32R32F target with the event's textures and sampler states: so the GPU works out the
    derivatives, the level, the anisotropy, the projection and the bias as it did for the event,
    and nothing about filtering, addressing, sRGB, comparison or an unbound sampler is emulated.
    One draw answers all four pixels.
  - `texldd` and `texldl` don't depend on the other pixels: one draw each, with the coordinate (and
    derivatives) from constants.
  - Transcendentals (`rcp`, `rsq`, `exp`, `log`, `pow`, `sincos`, and `nrm`'s and ps_1_x's divides'
    `rsq` and `rcp`) are a draw each of `BuildTranscendentalShader`'s, on the interpreter's flushed
    operands, picked per pixel like the coordinates.
  - The draws use the texture viewer's vertex shader and quad, and the overlays' render state but
    for the samplers (`D3D9SetDebugRenderState`). They need shader model 3; at most 65,536 per
    pixel.
  - The log says how many lookups, transcendentals and draws each debugged pixel took.
- **Which fragment** (5.10).
  - For ps_2_0 and later the readback is the original shader with the reading appended
    (`ReadbackShader::Original`): before main's `ret`, or the end, with its values to the render
    targets the shader doesn't write (three a pass for a shader writing oC0), two constants it
    doesn't use defined (the highest), ps_2_0 moved up to ps_2_x for `dsx`, and ps_3_0's vPos
    declared if it isn't. Its temps are free by then. Its own `texkill` and `oDepth` and the
    draw's alpha test then decide, as on the GPU, with oC0 to a target of the draw's format, since
    the alpha test compares at its precision (5.4). That reads the fragment the GPU wrote.
  - Otherwise a replacement reads the last fragment drawn that passes the depth and stencil tests
    (`ReadbackShader::Replacement`): for ps_1_x, a shader writing every target, a multisampled
    draw, a shader the runtime rejects with the reading appended, and a pixel whose every fragment
    was rejected. Then it's the one that would have been written without `texkill` and the alpha
    test, which is what there is to debug. The log says which fragment each debugged pixel is.
  - Multisampled draws: our target has the draw's sample count, the depth stencil is copied as it
    is, and the passes draw with `MULTISAMPLEANTIALIAS` FALSE. The GPU then shades the fragment
    covering the pixel centre there, as it shaded it for the draw, and writes every sample, so
    the resolve reading it back is exact (but -0 and denormals become +0). `MULTISAMPLEMASK` can't
    read sample 0 instead: the driver then shades at the sample (measured). D3D9 has no multiple
    render targets with multisampling, so these are read by a replacement, one value a pass.

### Debugging a fragment's primitive

Step 6.5 (`d3d9_step6_5_debug_primitive.md`): `DebugPixel` honours `DebugPixelInputs.primitive`,
which the pixel history window's "Debug Pixel" passes for the fragment it's on.

- **How.** The draw's parts are drawn as pixel history draws them (`D3D9DrawParts`,
  `d3d9_drawparts.h`, now shared): the readback is a replacement drawing the primitives up to the
  chosen one, from the draw's first vertex, with the depth, stencil and alpha tests off (and alpha
  to coverage), so the chosen primitive's fragment is the last one drawn at the pixel and its inputs
  are what's read, whether it was hidden, failed the stencil test, or was rejected by `texkill` or
  the alpha test. Everything else is the draw's, as for the other readbacks.
- **Instancing.** The primitive is counted in its instance, as pixel history gives it, so it's the
  primitive of the last instance that reaches the pixel with it: occlusion queries of each instance
  drawn alone, from the last, with and without the primitive. As D3D11 picks the last fragment with
  the primitive. That's the last fragment pixel history lists with it.
- **When it can't.** A primitive that doesn't reach the pixel (culled, elsewhere, or past the
  draw's count), or a draw that can't be drawn in parts (a patch, a UP draw whose data wasn't
  kept), is debugged as if no primitive was chosen, with a warning in the log, as D3D11 does.
- **The device's state** is now put back between the attempts at a pixel (the chosen primitive, the
  original shader, a replacement), which each change it: before, a replacement after the original
  saw the scissor test the original turned on.
- ps_1_x shaders can't be debugged at all until 5.9, primitive or not.
- `docs/how/how_debug_shader.rst`'s D3D9 section says to debug another fragment from the pixel
  history. It said D3D9 had no pixel history, which was out of date since 6.2.

Tested by `D3D9_Pixel_History` (its debugging part, see "Automated tests"): each draw with several
fragments at a probe (and the designed single ones), for each primitive the last fragment with it,
debugged with its primitive, against the shader output the GPU gave natively for that fragment with
the depth, stencil and alpha tests off: in the batches with and without a depth stencil, 336 of 336
output components bit for bit, among them 2 fragments hidden by the depth test, 2 failing the
stencil test, 2 rejected by the alpha test, the last instances of the instanced draws, point
sprites, lines and a fan. 6 fragments discarded by `texkill` can't be compared (natively they
output nothing) but debug. The fan's culled primitive and one past its count debug as no primitive
does. Fixed function and ps_1_x draws aren't debugged. Since 6.6 the same holds on every render
target format, a mip level, a cube face, sRGB writes and D16, D24S8 and D24X8 depth stencils (each
batch's split draws, all bit for bit). Since 6.7, a primitive of an instanced draw with 255
fragments at the probe isn't compared: debugging gives its last instance there, which may be past
the 255 listed and isn't recorded natively. Not covered: ps_1_x (5.9); multisampled draws with a
primitive (pixel history splits them since 6.6, but the test doesn't debug them); a wireframe
primitive with two fragments at the pixel (the last is read); choosing an instance.

Without a primitive, a draw whose depth stencil can't be copied for the readback (an INTZ texture,
5.10's "Not covered") still can't debug fragments its own earlier fragments let through: the
demo's stencil layers say there's nothing to debug. With their primitives they debug.

Tested by `D3D9_Shader_Debug_Zoo` (7 pixels in each of a ps_2_0, a ps_2_x and a ps_3_0 draw to
A32B32G32R32F targets, with perspective, against the demo's native readback and the replay; since
5.8 also 13 draws that look up or run transcendentals, and since 5.10 8 draws of which fragment)
and the unit tests (`renderdoccmd test unit "[psdebug]"`).

- The replay's pixels are the GPU's bit for bit. Of the debugger's output components, 109 of 140
  are bit for bit the GPU's (ps_2_0 21 of 28, ps_2_x 39 of 56, ps_3_0 49 of 56); the others are 1
  ulp off without derivatives, and up to 2.8e-6 (256 ulps of a small value) with them. They're the
  driver fusing a `mul` and the `add` after it, which fxc wrote apart (ps_2_0 and ps_2_a didn't
  use `mad` there); a derivative of the difference then magnifies it. Checked: with that
  pair fused, ps_2_x's worst pixel gives the GPU's value exactly from the inputs the debugger read.
  The test allows 1e-6 (ps_2_0) and 1e-5 (with derivatives) relative to the value, at least 1.
- `oDepth` matches the D24S8 target to its 24 bits.
- Lookups (5.8): at the 7 pixels of each of the 11 draws that look up (the list under "Automated
  tests"), all 588 output components are the GPU's bit for bit, anisotropic, cube, volume, border,
  sRGB, `SetLOD`, the shadow map's filtered comparisons and the unbound samplers included. They
  still are when the trace is stepped with the replay at another event.
- Transcendentals (5.8): an assembled ps_3_0 draw of `rcp`, `rsq`, `exp`, `log`, `sincos` and `pow`
  of inputs as they are is the GPU's bit for bit (56 of 56). In an HLSL draw, 52 of 56 are; the
  other 4, at 2 of 7 pixels, are at most 3.7e-7 off, where the driver works out the arguments
  another way than the bytecode (`sin` 50 ulps off from an argument an ulp or two off). The test
  allows 1e-6 there.
- Which fragment (5.10): at the 7 pixels of each of the 8 draws (the list under "Automated
  tests"), all 420 output components are the GPU's bit for bit, the multisampled draw's included.
  The 17 earlier draws give what they gave before through the original shader. Debugging the same
  pixels with the new parts turned off in a scratch build (each pixel's oC0 and oC1 against the
  GPU's):

  | Draw | 5.10 | 5.8's way: replacement, no depth or stencil writes | Replacement with the depth copy | Original without the depth copy | Original with oC0 to A32B32G32R32F |
  |---|---|---|---|---|---|
  | ps_3_0 depth (writes, `texkill`) | 7 of 7 | 0 | 2 | 0 | 7 |
  | ps_2_0 `texkill` | 7 of 7 | 2 | 2 | 7 | 7 |
  | ps_2_x alpha test | 7 of 7 | 2 | 2 | 7 | 7 |
  | ps_3_0 stencil (writes, `texkill`) | 7 of 7 | 0 | 2 | 0 | 7 |
  | ps_3_0 alpha test 8-bit | 7 of 7 | 0 | 0 | 7 | 0 |
  | ps_2_x point sprites, ps_3_0 centroid | 7 of 7 each | 7 | 7 | 7 | 7 |

- The unit tests run the original-with-reading shaders through the interpreter too: the
  original's oC0 and discards as they were, the values the replacement's, ps_2_0 moved up, the
  reading before main's `ret` with a subroutine after it, vPos declared once, the constants it
  takes, and what it refuses (ps_1_x, every target written).
- The unit tests run the generated lookup and transcendental shaders through the interpreter (each
  pixel's coordinate and operands, the constants they take) and the cache with a stand-in for the
  GPU (a quad's lookups in one call, `texldd`'s per pixel, transcendentals by their bits, what
  happens without the GPU or when it fails, and a quad stepped again from the cache).

Not covered: ps_1_x (5.9); `texkill` and the alpha test on multisampled draws (a replacement reads
them); a fragment covering some of a multisampled pixel's samples but not its centre, which isn't
found; centroid inputs in a partly covered multisampled pixel (read at the centre); a shader
writing all four targets; a depth stencil StretchRect can't copy (an INTZ texture, a lockable
format); relatively addressed constants reaching the two the reading defines; a GPU without
ps_2_x gradient instructions; lookups in divergent flow control
(each pixel's coordinate is what its neighbours had at the same instruction); `nrm`'s `rsq` against
the GPU's own `nrm`; how long a shader with many lookups takes to debug (each is a draw and a
readback); other GPUs.

### From Python and the UI

Step 5.11 (`d3d9_step5_11_finishing.md`) checked shader debugging as a user meets it, with no driver
change:

- **The python bindings.** `debug_api.py` (in the report's folder) runs a whole vertex and pixel
  session on the zoo's capture through the bindings alone, and passes in python 3.14 (the test
  module) and in qrenderdoc's embedded 3.6, with the same output:
  - `APIProperties.shaderDebugging` is on and `pixelHistory` off (on since step 6.2).
  - `DebugVertex` and `DebugPixel` give a `ShaderDebugTrace` with a `ShaderDebugger`, its inputs,
    constant blocks, samplers, source variables and `instInfo`; `ContinueDebug` gives the states
    in order until it gives none, and none again after that; every call stack starts with "main".
    The vertex's `oPos` is VS Out's, and the pixels' `oC0` the GPU's.
  - `DebugPixelInputs`' `sample` and `view` change nothing: a multisampled pixel with samples 0
    to 3 gives what the defaults give, the fragment at the centre. (`primitive` chooses the
    fragment since 6.5.) Its default is
    `ReplayController.NoPreference` (the docs' `NoPreference`; there's no `renderdoc.NoPreference`).
  - A ps_1_1 shader's reflection isn't debuggable and says why; `DebugPixel` there,
    `DebugThread` and `DebugMeshThread` (D3D9 has no compute or mesh shaders) give a trace without
    a debugger, and `ContinueDebug(None)` gives nothing.
  - The reflection's `encoding` is `D3D9Bytecode`. Its `debugInfo.encoding` is `Unknown`, with no
    source files, which is what it describes: the encoding of embedded source.
- **The UI.** qrenderdoc on the same capture, driven by a script on its UI thread: the mesh viewer,
  "Debug this Vertex" for the vs_2_x calls draw (a breakpoint in `l3`, Run, watches, the call stack
  `l3`, `l1`, `main`, and the outputs against VS Out), and in the texture viewer pixels of the
  anisotropic lookup and ps_3_0 draws (the lookup's value is the picked pixel, a breakpoint in the
  loop, vFace, vPos and the outputs against the GPU's). The ps_1_1 draw's Debug button is disabled.
  The debugger windows are opened with `DebugShader` as the buttons' handlers open them, since
  qrenderdoc has no PySide2 to click the buttons from inside: the handlers' own code (finding the
  vertex from the selected row) isn't covered.
- **The docs.** `docs/how/how_debug_shader.rst` lists D3D9 among the APIs that debug shaders, says
  what D3D9 debug information is read (the constant table, not `/Zi`'s), and has a section on what
  can be debugged, the names, how a pixel is read and which fragment is debugged. Not built here
  (no Sphinx on this machine).

## Pixel history

`d3d9_pixelhistory.cpp`, built in chunks (see "Step 6 plan"). Step 6.2 lists the events that wrote
a pixel, with the pixel's values before and after each (`d3d9_step6_2_events_values.md`). Step 6.3
says why a draw's fragments failed (`d3d9_step6_3_failures.md`). Step 6.4 splits a draw into its
fragments, with their primitives and shader outputs (`d3d9_step6_4_fragments.md`). Step 6.6 covers
every render target format, mip levels and cube faces, depth stencil formats, multisampled targets
and sRGB writes (`d3d9_step6_6_formats_targets.md`). Step 6.7 runs upstream's shared checks and
blend test, and documents it (`d3d9_step6_7_finishing.md`).

How it works:
- **The events.** The replay controller passes the target's write events up to the current one, from
  `GetUsage`: draws with it bound as a render target, or as the depth stencil with the depth or
  stencil test on; Clear and ColorFill; StretchRect, UpdateSurface and UpdateTexture; and
  GenerateMipSubLevels. The frame is replayed up to each in turn with the counters' partial replays
  (`ReplayLog(start, event, eReplay_WithoutDraw)`, then the event alone). An event that didn't
  write the pixel is replayed with the next range.
- **Which draws touched the pixel.** The draw is replayed inside an occlusion query with the
  constant colour shader of the vertex shader's model (ps_3_0 for vs_3_0, ps_2_0 for the others and
  fixed function, as the overlays use) and a one pixel scissor rect, with culling, the depth and
  stencil tests, the alpha test, user clip planes and colour writes off, then the draw is replayed
  as it was. So, as on D3D11, a draw is listed if it rasterises anything at the pixel, whether or
  not its fragments then pass their tests. A draw is checked only where the target is bound: the
  usage is per texture, so a draw to another level or face of it isn't.
- **Why a draw failed.** For a listed draw, the query is repeated with the pipeline's stages turned
  back on one after another, in the order the GPU runs them, each with the ones before it:
  1. culling, when `CULLMODE` isn't NONE: `backfaceCulled`;
  2. user clip planes, when `CLIPPLANEENABLE` has any: `viewClipped`, the closest flag;
  3. the scissor test, decided on the CPU from the scissor rect: `scissorClipped`;
  4. the sample mask, when it isn't all ones: `sampleMasked`;
  5. the pixel shader (texkill), with the alpha test and alpha to coverage, unless it's fixed
     function with neither: `shaderDiscarded`;
  6. the depth test, with a depth stencil bound: `depthTestFailed`;
  7. the stencil test, two-sided too: `stencilTestFailed`.

  The first stage that leaves nothing at the pixel is the reason, and the later ones aren't run.
  Depth, stencil and colour writes stay off. D3D11 tests each stage on its own and checks them in
  this order; turning them on cumulatively gives the same answer with fewer assumptions. These are
  a draw's failure when it isn't split into fragments, or has one.
- **The fragments within a draw** (6.4). A draw that reaches the pixel shader at the pixel is one
  modification per fragment, in the order the GPU draws them. A fragment is one primitive reaching
  the pixel shader there, with culling and clip planes on, as D3D11 counts: a culled primitive
  isn't a fragment.
  - **Which primitives.** The draw's parameters come from its chunk (DrawPrimitive,
    DrawIndexedPrimitive, the UP draws with the data kept at load), and its instancing from the
    streams' frequencies. Drawing its first n primitives draws the whole instances before, then
    the start of the next instance alone with the instance streams moved on to it. Every part
    starts at the draw's first vertex, which keeps strips' windings (6.1). The count of what the
    first n reach at the pixel finds each fragment's primitive by bisection, and drawn in full
    this way the draw has to reach the pixel as often as itself.
  - **The pixel after each.** The pixel is put back as it was before the draw: the colour with a
    1x1 StretchRect from a copy, the depth stencil with `WriteDepthStencilPixel` (`d3d9_depth.cpp`),
    which writes the stored integers exactly. Then the primitives up to the fragment's are drawn
    with the draw's own state, scissored to the pixel, inside an occlusion query, and the pixel is
    read: that's its `postMod`, and its `preMod` is the one before's. Blending, the depth test and
    the stencil test all see the fragments before it, and the stencil after each is known exactly.
  - **Whether it passed.** The query counts one more than the fragment before's.
  - **Whether the shader discarded it** (texkill, the alpha test, alpha to coverage). The count of
    the same primitives with the shader and no depth or stencil test doesn't grow.
  - **Its shader output.** The same primitives drawn into an A32B32G32R32F target at the target's
    index, other targets unbound, with blending and sRGB writes off, colour writes on, and the
    depth test ALWAYS writing depth (stencil off). So it's the last fragment the shader kept, as
    it output it, with its depth as the depth stencil stores it. A discarded fragment has none:
    zeros, depth -1. The stencil is -2, since shaders don't output it.
  - **Why it failed.** A fragment that wasn't discarded and didn't pass failed the depth test if
    its depth doesn't pass the draw's ZFUNC against the stored depth before it (raw values), and
    otherwise the stencil test.
  - **Single fragments.** A draw with one fragment keeps the draw's failure and its values, and
    gets its shader output and primitive.
  - **`primitiveID`** is the primitive in its instance, as `SV_PrimitiveID` counts.
  - **At most 255 fragments**, as the other APIs count them in 8 bits of stencil. Past that, as on
    the other APIs, the first 255 are listed, and the 255th's `postMod` is the draw's, standing
    for the rest (6.7; before, the 255th was the last primitive, which upstream's blend test
    found). The bisection stops once it has found 255.
- **Clears and copies** are decided on the CPU. Each Clear, ColorFill, StretchRect and UpdateSurface
  keeps where it writes when the capture loads (`D3D9WriteRegion`, from its chunk): a Clear writes
  inside the device's viewport, its scissor rect when the scissor test is on, and its rects; the
  others only in their destination rectangle, of their destination subresource. UpdateTexture and
  GenerateMipSubLevels are listed for every pixel of what they write (every level of the
  destination, the levels below the top one).
- **Values.** A colour target's pixel is copied with a 1x1 StretchRect into a 1x1 render target of
  its format (a 1x1 render target texture for formats that only exist as textures), read back with
  GetRenderTargetData into a 1x1 system memory surface, or a 1x1 system memory texture's level for
  A8, L8 and L16, which have no system memory surfaces (6.6), and decoded as pick pixel decodes. A
  multisampled target's copy is that pixel resolved. A depth stencil's pixel is read with the depth and stencil tests, the readback's
  bisection scissored to the pixel (`ReadDepthStencilPixel` in `d3d9_depth.cpp`); lockable depth
  formats are locked. A colour target's draws have the bound depth stencil's depth and stencil too.
- **Multisampled targets** (6.6). The values are resolved. A draw is split as on single sampled
  targets, with the counts in samples, when it doesn't use the depth stencil (neither test on),
  since the depth stencil's samples can't be put back:
  - the pixel is kept with a 1x1 StretchRect into a 1x1 multisampled target of the same format and
    type, and put back the same way, which keeps each sample (6.6's probe);
  - the depth stencil, if one is bound, is read for each fragment but not written back;
  - a fragment's shader output is drawn into the single sampled float target, with the depth
    stencil unbound, so it's the output at the pixel centre, where the GPU runs the shader. It's
    known when the fragment's primitive covers the centre (the count there grows with it), and
    otherwise unknown (`shaderOut` invalid), as it is under a sample mask, which moves the shader to
    a sample. It has no depth.
  - A sample chosen in `sub.sample` doesn't change the values, which D3D9 can't read per sample. It
    says whether the sample mask removed a draw there: `sampleMasked` when the mask leaves that
    sample out, as D3D11 decides. With all samples (~0) the mask fails a draw where it leaves nothing
    at the pixel (the occlusion query), as before.
- **Subresources.** A texture's level or a cube face is the surface at `sub`'s mip and slice. Draws
  and clears are listed only where that surface is bound, and ColorFill, StretchRect and
  UpdateSurface only into it, though the controller passes every event that wrote the texture.
- **What's reported,** as on D3D11 and as upstream's shared test expects: one modification per
  event, with `preMod` and `postMod`. A clear is a modification of its own and its `shaderOut` is
  what it wrote; copies and GenerateMipSubLevels are `directShaderWrite`. A draw that isn't split
  has no known shader output (invalid), with no depth or stencil (-1): until 6.7 they were 0,
  which upstream's shared checks found. A colour target's clears
  and copies have no depth (-1), a depth target's modifications no colour (0). A depth stencil that
  can't be read gives -2, unknown.

Decisions:
- Both values are read for every event, rather than taking an event's `preMod` from the one
  before's `postMod`: the depth stencil of a colour target's draws is also written by events that
  aren't the target's, and a lockable render target can be written by locks, which the controller
  doesn't pass.
- D3D9 can't tell a draw without pixel output from one with: `unboundPS` is never set. Its demo
  draws "Unbound Shader" with a vs_2_0 shader and fixed function pixel processing instead.
- User clip planes are `viewClipped`. No flag is for them, and that one ("viewport clipping") is the
  closest: they clip as the view volume does. qrenderdoc didn't show `viewClipped`, since no API set
  it, so `PixelHistoryView.cpp` now does, as "View clipped".
- A8 targets' values are their alpha (pick pixel's channels), which the pixel history window showed
  as the red channel, 0, on every API. `PixelHistoryView.cpp` now shows "A:" and a grey swatch for
  A8, as the texture viewer does (6.6, seen in its screenshots).
- The sample mask is tested as the GPU applies it, so it only fails on multisampled targets: on
  single sampled ones D3D9 ignores it (measured: a mask of 0 draws there).
- Fragments are found by drawing parts of the draw rather than by counting them in stencil, as
  D3D11 does and the plan said. Counting in stencil replaces the draw's own stencil test, needs a
  depth stencil of its own that only approximates the draw's depth, and can't say where a
  discarded fragment was. So D3D11 draws each primitive alone to find discards, and its fragments'
  values after them blend onto each other.
- The stencil after a draw's fragments is reported, not -2 ("unknown") as D3D11 does: D3D9 knows it
  exactly. Upstream's shared test expects -2 between a draw's fragments, so the D3D9 test runs it
  checking instead that the stencil is known and chains from one fragment to the next (6.7).

- A multisampled target's fragment that doesn't cover the pixel centre has no known shader
  output: D3D9 shades it at the centre, which a single sampled target doesn't reach, and a
  multisampled float target's resolve averages it with the other samples. Reporting it unknown
  is honest; the GPU's value at the samples can't be read.

- **Upstream's shared checks** (6.7). `D3D9_Pixel_History` also runs `rdtest.Pixel_History`, the
  checks D3D11, D3D12, GL and Vulkan run, on its two batches with their draws (A8R8G8B8 with INTZ,
  and with no depth stencil). They pass, with what D3D9 can't do taken out of what they expect:
  `unboundPS` (D3D9 can't tell a draw without pixel output), the depth clipped draw (depth
  clipping can't be turned off), "No Output Shader" (D3D9 has no pixel shaders without output),
  and the unknown stencil between fragments (D3D9 knows it). The demo's "300 Instances" reads its
  instance data, and "Sample Colouring" is drawn in the colour D3D11's shader gives sample 0, the
  only one on single sampled targets, since D3D9 has no sample index.
- **A busy pixel** (6.7). `D3D9_Blend_Pixel_History`, upstream's blend test on a D3D9 port of
  `D3D12_Blend`: 31 red triangles in 5 draws, 255 green in one, 512 blue in one, and all 783 in
  one, additively blended into an A32B32G32R32F target. The pixel they all cover has 798
  modifications from 10 events, 796 of them fragments of the 8 draws, each with its primitive, its
  shader output and the blended value after it, within a 256th as upstream checks, and the last value is the replay's.
  It took 0.3 seconds on the RTX 4070 Ti. A history's cost is mostly per fragment: each is a
  bisection of occlusion queries over the draw's primitives and a replay of the primitives up to
  it, from the pixel put back.
- **The docs.** `docs/how/how_inspect_pixel.rst` has a D3D9 section: what's listed, how fragments
  are found, and what differs from the other APIs.

Limitations:
- Depth clipping can't be turned off (6.1), so a draw whose fragments at the pixel are all outside
  the depth range isn't listed: D3D11 lists it as depth clipped.
- A draw made while a state block is being recorded can't be checked, since the query's state calls
  would go into the state block, so it's listed whether or not it touched the pixel.

- Depth clipping also can't be reported, for the same reason: `depthClipped` is never set.
- A query that doesn't come back (a lost device) leaves the draw listed and not failed.
- Draws aren't split into fragments on multisampled targets when they use the depth stencil (its
  samples can't be put back), with a depth stencil that can't be written back exactly (D32, read
  to 24 bits, and D24FS8), or for patches. They're one modification, with no shader output or
  primitive.
- Multisampled values are resolved: per sample values can't be read on D3D9.
- A primitive with more than one fragment at the pixel (lines of a wireframe triangle meeting there)
  is one fragment: drawing the first n primitives can't tell them apart.
- The instance a fragment came from isn't reported, only its primitive in the instance.
- When a fragment fails and both the depth and the stencil test are on, which failed is decided by
  comparing its depth with the stored one before it: the depth test if that fails, as it comes first.

Tested by `D3D9_Pixel_History` (see "Automated tests"): 56 probe pixels of 25 batches, the
colour target of each and the depth stencil of those with one, every listed event's values against
the GPU's native values, every listed draw's failure against the native run's queries, and every
fragment's primitive, failure, shader output and values against the native run's. Since 6.5 that
includes a fan with a culled triangle, line lists and strips, point lists, point sprites,
DrawIndexedPrimitiveUP, an instance divisor of 2 and alpha tested ps_3_0 layers; and debugging the
fragments with their primitives ("Debugging a fragment's primitive"). Since 6.6
(`d3d9_step6_6_formats_targets.md`) every render target format, a mip level, a cube face, sRGB
writes, D16, D24S8 and D24X8 depth stencils, and fragments on a 4x target, where a fragment
that doesn't cover the pixel centre has no shader output and a chosen sample is masked as the
sample mask says. Since 6.7 (`d3d9_step6_7_finishing.md`) upstream's shared checks on two batches,
and `D3D9_Blend_Pixel_History`'s 798 modifications at one pixel. Not covered: multisampled depth
stencils (not split, and not in the demo), D32 and D24FS8 (not split), other GPUs.

## Pixel shader interpreter (steps 5.5 and 5.6)

`d3d9_ps_emulate.*` (`D3D9Emu`, portable and unit tested) runs ps_1_1 to ps_3_0 shaders for pixel
shader debugging, fed from the GPU since 5.7 ("Debugging pixel shaders" above). Tested in
`d3d9_step5_5_ps_interpreter.md` (ps_2_0 to ps_3_0) and `d3d9_step5_6_ps1_interpreter.md`
(ps_1_x).

- **A quad at a time.** `PSQuad` runs a 2x2 quad's four pixels in lockstep: each `Step` runs one
  instruction in every pixel that hasn't finished, and records what one chosen pixel changed (old
  values included, like the vertex interpreter's `VSRegisterChange`). Before the step, each
  pixel's `dsx`, `dsy`, `texld`, `texldp` or `texldb` source is read in all four pixels, so an
  instruction writing its own source (`dsx r0, r0`) doesn't change what its neighbours see.
- **Derivatives** are per quad, as measured: `dsx` is the top row's difference and `dsy` the left
  column's, in all four pixels; `texldp`'s are of the coordinate after the divide by w.
- **Inputs** (`PSInputs`): `v0`-`v9`, `t0`-`t7`, `vPos` and `vFace`, whatever the caller gives.
  Pixels outside the primitive need extrapolated inputs, as the GPU's helper pixels have.
- **Outputs:** `oC0`-`oC3` and `oDepth`, with which were written. `texkill` marks the pixel
  discarded and it runs on to the end, as on the GPU.
- **Sampling** goes through `PSCallbacks::Sample`, with the kind of lookup, the sampler and the
  type its `dcl` gives, the coordinate (before `texldp`'s divide), the derivatives, and
  `texldb`'s bias or `texldl`'s level. For `texld`, `texldp` and `texldb` also the coordinate in
  each pixel of the quad, and which pixel this is (5.8, which looks them up on the GPU). The
  sampler's swizzle applies to what it returns.
- **Transcendentals** (`rcp`, `rsq`, `exp`, `log`, `pow`, `sincos`, and `nrm`'s `rsq`) go through
  `PSCallbacks::Transcendental`, by default `CPUTranscendental`: the C library with the GPU's
  special cases.
- **Arithmetic** follows "What the GPU does with pixel shaders" above. Choices made without a
  measurement: `cmp` moves the value it picks unchanged (only the condition is flushed), `abs`
  keeps denormals, `setp`/`if_*`/`break_*` compare flushed values, `texkill` tests its write mask's
  components with denormals as zero, `nrm`'s w is src.w times the factor, `crs` isn't fused,
  `vPos.zw` are 0.
- **Shared with the vertex interpreter:** `ProgramLayout` (flow control matching, labels,
  literals), `FlowRegisters` (`p0`, the loop and call stacks) and the small helpers, moved out of
  `VSEmulator` unchanged. The flow control runs the same way. The helpers (`ApplyMod`,
  `Saturate`, `Compare`, `ConstantRegisterOffset`) are `D3D9_FORCE_INLINE` in `d3d9_vs_emulate.h`:
  with plain `inline`, called from two files, the whole program optimisation stopped inlining them
  into the vertex loop and VS Out was a third slower in Release. Forced, Release `RunPostVS`
  takes 147-148 ms against 150-151 ms before 5.5 (`[d3d9bench]`). `static inline` copies were 5%
  faster again (139-141 ms), but the macro was kept as the clearer code.

ps_1_x (step 5.6) runs on the same quad and arithmetic, with what the GPU was measured doing
("What the GPU does with pixel shaders" above):
- **Registers:** ps_1_1 to ps_1_3's `t#` are texture registers (`PSRegisters::t`), written by the
  texture instructions and read by arithmetic; each texture instruction samples the stage, and
  reads the coordinate set (`PSInputs::t`), its destination names. ps_1_4's `t#` are the
  coordinates, and `texld r#` samples the stage `r#` names. `texm3x2pad`/`texm3x3pad` keep their
  dot product in their register's x, which shaders can't read but a debugger can show.
- **Clamps:** constants to [-1, 1] as they're read, before the modifier (not `texm3x3spec`'s eye
  vector); r0 to [0, 1] when it's copied to oC0 at the end; `texcoord` all four components;
  `texbeml`'s luminance. Nothing else.
- **Co-issued pairs** run as one step, both halves reading before either writes. A register both
  halves write (`r0.rgb`, `r0.a`) is reported once, with its value from before the pair.
- **Texture stage state** comes in `PSStageState` (bump matrix, luminance scale and offset,
  `D3DTTFF_PROJECTED`), passed to `PSQuad::Start`; 5.9 fills it.
- **Lookups** go through `PSCallbacks::Sample` with the coordinate the instruction works out
  (bumped, reflected, projected), its derivatives across the quad, and `type` `Unknown`, since
  ps_1_x declares no samplers.
- **Divides** (`_dz`, `_dw`, projected `tex`, the reflection, `texdepth`, `texm3x2depth`) multiply
  by `rcp` through `PSCallbacks::Transcendental`, since that matched the GPU's `texcrd` and a true
  divide didn't.
- Choices made without a measurement: `texdepth` and `texm3x2depth` give 1 for a zero divisor and
  aren't clamped; `texbem`/`bem` add `fma(M10, g, M00 * r)` to u; unused lookup components are 0;
  `phase` keeps alpha, which the validator stops shaders reading.

Tests (`renderdoccmd test unit "[psemu]"`):
- Hand-assembled shaders check 5.4's measured special cases bit for bit, the quad's derivatives
  and lookups, `texkill`, divergent flow control with `v[aL]`, `vPos` and `vFace`, predication,
  the callbacks, and what it refuses. For ps_1_x: the clamps, `cnd`, co-issue, each texture
  instruction's formula, stage and derivatives, projection, the depth instructions and a ps_1_4
  shader with `phase`. Each run is stepped again per pixel, checking the reported changes account
  for everything.
- Compiled shaders (`d3d9_ps_test_data.h`, from a generator in the report's folder): 10 HLSL
  shaders, compiled by D3DCompile for ps_2_0, ps_2_a and ps_3_0 where they fit, 26 cases, run
  natively on a 4x4 float target with the inputs each pixel saw read back. The interpreter
  discards the same pixels and matches every output within 1e-5 absolute or 1e-4 relative. All is
  bit-exact except values from transcendentals (at most 1.6e-6 relative, 5.1e-6 for the
  trigonometry) and `normalize` (1.25e-7). `renderdoccmd test unit "[d3d9psstats]"` prints the
  numbers.
- Assembled ps_1_x shaders (`d3d9_ps1_test_data.h`, from a generator in the 5.6 report's folder):
  29 ps_1_1 to ps_1_4 cases with a float texture and bump matrix on each of stages 0-5, run
  natively the same way. The same pixels are discarded and r0 matches bit for bit, but for two
  `texcrd _dw` values 1 ulp apart through the GPU's `rcp`.

Not covered here: cube and volume lookups, mips, filtering and bias against the GPU (the test
textures have one point-sampled level, and ps_1_x's 3D lookups sampled 2D textures); since 5.8 the
pixel debugger makes its lookups on the GPU, and the zoo covers them for ps_2_0 to ps_3_0. Bump
map formats such as V8U8; derivatives inside divergent flow control; `oDepth` (also
from `texdepth`/`texm3x2depth`) and partial-mask `texkill` against the GPU; projection with fixed
function vertex processing; other GPUs.

## Inspecting a capture

Captures can also be dumped without replaying them:

```
renderdoccmd convert -f capture.rdc -o capture.zip.xml -c zip.xml
```

The XML has every chunk with its parameters: how each referenced object was created, the contents
of each referenced object when the frame started (`InitialContents`), the device state at the start
of the frame (in `BeginCaptureFrame`), and the calls made during the frame, including the data each
Unlock wrote. With `-c zip.xml` the contents are stored as files in the zip next to the XML.

## Code layout

- `d3d9_hooks.cpp` - hooks Direct3DCreate9/Ex. The D3DPERF hooks live in `driver/d3d11/d3d9_hooks.cpp`
  and pass the markers on to D3D9 devices (`WrappedD3DDevice9::PerfMarker`).
- `d3d9_direct3d.cpp` - IDirect3D9(Ex) wrapper, device creation.
- `d3d9_device.cpp` - device lifetime, device-owned objects, Reset, overlay, capture start/end.
- `d3d9_device_wrap.cpp` - every IDirect3DDevice9(Ex) method.
- `d3d9_device_serialise.cpp` - serialisation of every recorded call, reading captures. Most of the
  `Serialise_` functions and the recording versions of simple device methods were generated from a
  table of the API, so they follow one pattern; edit them by hand now.
- `d3d9_contents.*` - resource contents: reading them back, shadow copies, lock tracking. The
  comment at the top of `d3d9_contents.h` describes how each kind of object is read.
- `d3d9_depth.cpp` - reading back depth stencils that can't be locked (whole, or a pixel for pixel
  history), and writing them at replay (whole, or a pixel for pixel history).
- `d3d9_replay.*` - the replay driver the replay controller talks to (`D3D9Replay`), and creating
  the replay device.
- `d3d9_postvs.*` - post-transform vertices for the mesh viewer (3e), on the CPU with
  `d3d9_vs_emulate.*` (vertex shader interpreter, which can step for debugging, vertex fetch,
  running a draw) and
  `d3d9_ffp_vertex.*` (fixed function vertex processing). The last two are portable and unit
  tested. `d3d9_postvs.h` has the snapshot of a draw that VS Out and debugging both use.
- `d3d9_shaderdebug.cpp` - shader debugging: `DebugVertex`, `DebugPixel` (reading the pixel's
  inputs back from the GPU, from the fragment it wrote or the chosen primitive's), `ContinueDebug`, `FreeDebugger`. The traces are made by
  `d3d9_vs_debug.*` (`D3D9Emu::VSDebugger`, and `StepDebugger`, which both debuggers share) and
  `d3d9_ps_debug.*` (`D3D9Emu::PSDebugger`, the shaders that read the inputs back and that make
  lookups and transcendentals on the GPU, and `PSLookupCache`), which are portable and unit
  tested. `GPULookups` in `d3d9_shaderdebug.cpp` draws those.
- `d3d9_bytecode_build.h` - builds shader bytecode a token at a time, for the pixel debugger's
  generated shaders and the unit tests' hand-assembled ones (`d3d9_bytecode_test.h`).
- `d3d9_ps_emulate.*` - the ps_1_1 to ps_3_0 interpreter (steps 5.5 and 5.6), portable and unit
  tested, with `d3d9_ps_test_data.h` (compiled shaders and the GPU's results) and
  `d3d9_ps1_test_data.h` (assembled ps_1_x shaders and the GPU's results) for its tests.
- `d3d9_replay_device.cpp` - the replay side of the device: loading, replaying the frame, the
  event list, writing contents.
- `d3d9_overlay.cpp` - the texture viewer's overlays, `IsRenderOutput` and `GetPassEvents` (phase
  3e).
- `d3d9_counters.cpp` - the GPU duration and samples passed counters.
- `d3d9_pixelhistory.cpp` - pixel history: which events wrote a pixel, its values before and
  after each, why a draw's fragments there failed, and the fragments within a draw.
- `d3d9_drawparts.h` - `D3D9DrawParts`: a draw's parameters from its chunk, to draw its first
  primitives or one instance's, for pixel history and for debugging a fragment's primitive.
- `d3d9_pipestate.cpp` also records resource usage while loading (`AddDrawUsage`, `GetUsage`).
- Failed calls: `RecordFailedCall` (`d3d9_device.h`, `d3d9_device.cpp`), the `RECORD_FAILED_CALL`
  macros in `d3d9_device_wrap.cpp`, and `Serialise_FailedCall` in `d3d9_device_serialise.cpp`.
- `d3d9_customshader.cpp` - the texture viewer's custom display shaders: their prefix, building
  them and drawing them.
- `d3d9_shaderedit.cpp` - shader editing: building shaders from HLSL, assembly or bytecode
  (`BuildShaderBytecode`, which custom shaders use too) and replacing the application's.
- `d3d9_resources.*` - the wrapper base class and the resource wrappers. The comment at the top of
  `d3d9_resources.h` describes the lifetime model (external vs internal references, who holds real
  references, child objects).
- `d3d9_state.*` - the object bindings the device tracks itself, which state blocks snapshot.
- `d3d9_swapchain.*`, `d3d9_manager.*`, `d3d9_serialise.cpp` (struct serialisation),
  `d3d9_stringise.cpp` (chunk and enum names).

Tests: `util/test/demos/d3d9/`.
