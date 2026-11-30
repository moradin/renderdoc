/******************************************************************************
 * The MIT License (MIT)
 *
 * Copyright (c) 2019-2026 Baldur Karlsson
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 ******************************************************************************/

#include <functional>
#include <map>
#include "d3d9_test.h"

typedef HRESULT(WINAPI *pD3DAssemble)(LPCVOID pSrcData, SIZE_T SrcDataSize, LPCSTR pSourceName,
                                      const D3D_SHADER_MACRO *pDefines, ID3DInclude *pInclude,
                                      UINT Flags, ID3DBlob **ppShader, ID3DBlob **ppErrorMsgs);

#define CHECK_HR(expr)                                    \
  do                                                      \
  {                                                       \
    HRESULT check_hr = (expr);                            \
    if(FAILED(check_hr))                                  \
      TEST_ERROR("%s failed: %x", #expr, (UINT)check_hr); \
  } while(0)

RD_TEST(D3D9_Pixel_History, D3D9GraphicsTest)
{
  static constexpr const char *Description =
      "Tests pixel history. Each batch draws D3D11_Pixel_History's draws (the shared PixelHistory "
      "vertices, with the same markers where D3D9 has the feature), then D3D9's own writes: clears "
      "with rects and with the viewport and scissor, ColorFill, StretchRect, UpdateSurface, a "
      "fixed function draw and an indexed one, draws that fail D3D9's tests (the alpha test, "
      "texkill, two-sided stencil, a user clip plane and the sample mask), and draws with several "
      "fragments at a pixel (blended, stencil, discarded and alpha tested layers, a strip, a fan, "
      "lines, points, point sprites, DrawIndexedPrimitiveUP, instances, an instance divisor). A "
      "4x multisampled batch has the clear, the failing draws and the fragment draws that need no "
      "depth stencil, and so do batches for each other render target format, a mip level, a cube "
      "face and sRGB writes; batches for D16, D24S8 and D24X8 have the draws that use the depth "
      "stencil. Run natively, its third "
      "frame records each probe pixel before the batch and after every event (colour, depth and "
      "stencil, for draws what they rasterise there as each stage of the pipeline is turned on, "
      "and each fragment's primitive, shader output, its output without the alpha test and the "
      "pixel after it) in "
      "D3D9_Pixel_History_reference.txt in its tmp folder.";

  // the vertices' colours, as D3D11_Pixel_History's ProcessColor: negative is an overflow
  const std::string common = R"EOSHADER(

#define ALPHA_ADD 1.75
#define DISCARD_X 150

float4 ProcessColor(float4 col)
{
  float4 ret = col;
  if(col.x < 0.0f) ret.x = 100000.0f;
  if(col.y < 0.0f) ret.y = 100000.0f;
  if(col.z < 0.0f) ret.z = 100000.0f;
  return ret;
}

)EOSHADER";

  const std::string vertex = R"EOSHADER(

float4 main(float3 pos : POSITION, float4 col : COLOR0, out float4 outCol : TEXCOORD0) : POSITION
{
  outCol = ProcessColor(col);
  return float4(pos, 1.0f);
}

)EOSHADER";

  // "300 Instances": D3D9 draws an instanced draw whose shader reads nothing from the instance
  // stream once, so this adds the instance data, zeros, to the position
  const std::string instancesVertex = R"EOSHADER(

float4 main(float3 pos : POSITION, float4 col : COLOR0, float4 inst : TEXCOORD1,
            out float4 outCol : TEXCOORD0) : POSITION
{
  outCol = ProcessColor(col);
  return float4(pos + inst.xyz, 1.0f);
}

)EOSHADER";

  // "Sample Colouring": D3D9 has no sample index, so this is D3D11_Pixel_History's colour for
  // sample 0, the only one on single sampled targets
  const std::string samplePixel = R"EOSHADER(

float4 main() : COLOR0
{
  return float4(1, 0, 0, 1 + ALPHA_ADD);
}

)EOSHADER";

  // D3D9's VPOS is the pixel's integer coordinates, D3D11's SV_Position its centre: this discards
  // the column D3D11's does
  const std::string pixel = R"EOSHADER(

float4 main(float4 col : TEXCOORD0, float2 vpos : VPOS) : COLOR0
{
  if(abs(vpos.x - DISCARD_X) < 0.5f)
    discard;
  if(col.x > 10000 && col.y > 10000 && col.z > 10000)
    discard;
  return col + float4(0, 0, 0, ALPHA_ADD);
}

)EOSHADER";

  // D3D9 has no draws without pixel output: "Unbound Shader" draws with a vs_2_0 shader and the
  // fixed function pixel pipeline instead
  const std::string vertex2 = R"EOSHADER(

float4 main(float3 pos : POSITION, float4 col : COLOR0, out float4 outCol : COLOR0) : POSITION
{
  outCol = col;
  return float4(pos, 1.0f);
}

)EOSHADER";

  // the failure tests' shaders: the vertex colour, and texkill where its alpha is below 0.5
  const std::string plainPixel = R"EOSHADER(

float4 main(float4 col : TEXCOORD0) : COLOR0
{
  return col;
}

)EOSHADER";

  const std::string killVertex = R"EOSHADER(

float4 main(float3 pos : POSITION, float4 col : COLOR0, out float4 outCol : COLOR0,
            out float4 kill : TEXCOORD0) : POSITION
{
  outCol = col;
  kill = col.aaaa - 0.5f;
  return float4(pos, 1.0f);
}

)EOSHADER";

  const std::string killPixel20 = R"EOSHADER(

float4 main(float4 col : COLOR0, float4 kill : TEXCOORD0) : COLOR0
{
  clip(kill.x);
  return col;
}

)EOSHADER";

  const std::string killPixel11Asm = "ps_1_1\ntexkill t0\nmov r0, v0\n";

  // the instanced fragment tests: the colour is the instance's
  const std::string instVertex = R"EOSHADER(

float4 main(float3 pos : POSITION, float4 inst : TEXCOORD1, out float4 outCol : TEXCOORD0) : POSITION
{
  outCol = inst;
  return float4(pos, 1.0f);
}

)EOSHADER";

  // the native run's own shaders: a constant colour for the coverage queries, as pixel history's
  const std::string whitePixel = R"EOSHADER(

float4 main() : COLOR0
{
  return float4(1, 1, 1, 1);
}

)EOSHADER";

  // a quad over the whole target, in clip space
  const std::string quadVertex = R"EOSHADER(

float4 main(float4 pos : POSITION) : POSITION
{
  return pos;
}

)EOSHADER";

  // an INTZ depth stencil's depth. c0.xy: 1 / its size
  const std::string depthPixel = R"EOSHADER(

sampler2D depth : register(s0);
float4 invSize : register(c0);

float4 main(float2 vpos : VPOS) : COLOR0
{
  return tex2D(depth, (vpos + 0.5f) * invSize.xy).rrrr;
}

)EOSHADER";

  // one bit of stencil, added up with blending
  const std::string bitPixel = R"EOSHADER(

float4 bit : register(c0);

float4 main() : COLOR0
{
  return bit;
}

)EOSHADER";

  // a depth for the native run's bisection of depth stencils that can't be sampled
  const std::string depthOutPixel = R"EOSHADER(

float4 depth : register(c0);

float4 main(out float d : DEPTH) : COLOR0
{
  d = depth.x;
  return float4(0, 0, 0, 0);
}

)EOSHADER";

  struct FFVertex
  {
    float x, y, z, rhw;
    D3DCOLOR col;
  };

  // The failure tests' draws are in columns of two 12x12 squares, from x = 20 every 20 pixels: one
  // that fails, at y 262 to 274, and one that passes, at y 276 to 288
  static constexpr int NumTestColumns = 8;
  // The fragment tests' draws are 12x12 squares from x = 222 every 16 pixels at y 22 to 34, each
  // probed at (2, 8) into it, which only the square's first triangle covers. Then one at (240, 46),
  // the layers partly covering (320, 30), and the topologies' at y 62 to 74 from x = 222 every 16
  // pixels, probed the same way.
  static constexpr int NumFragmentColumns = 6;
  static constexpr int NumTopologyColumns = 8;
  static constexpr int NumFragmentProbes = NumFragmentColumns + 2 + NumTopologyColumns;

  // the pixels the shared Pixel_History test looks at, then D3D9's own writes' ones, then the
  // failure tests' (a failing and a passing one per column), then the fragment tests'
  static constexpr int NumProbes = 24 + NumTestColumns * 2 + NumFragmentProbes;
  const int Probes[NumProbes][2] = {
      {110, 100},
      {170, 140},
      {170, 160},
      {150, 250},
      {330, 145},
      {340, 145},
      {330, 102},
      {318, 102},
      {346, 102},
      {106, 248},
      {275, 258},
      {60, 130},
      {60, 50},
      {330, 200},
      {200, 250},
      {60, 80},
      {105, 50},
      {60, 160},
      // D3D9's writes
      {30, 30},
      {52, 30},
      {60, 30},
      {330, 30},
      {370, 30},
      {355, 60},
      // the failure tests
      {26, 268},
      {26, 282},
      {46, 268},
      {46, 282},
      {66, 268},
      {66, 282},
      {86, 268},
      {86, 282},
      {106, 268},
      {106, 282},
      {126, 268},
      {126, 282},
      {146, 268},
      {146, 282},
      {166, 268},
      {166, 282},
      // the fragment tests
      {224, 30},
      {240, 30},
      {256, 30},
      {272, 30},
      {288, 30},
      {304, 30},
      {242, 54},
      // the layers partly covering a pixel
      {320, 30},
      // the topologies
      {224, 70},
      {240, 70},
      {256, 70},
      {272, 70},
      {288, 70},
      {304, 70},
      {320, 70},
      {336, 70},
  };

  // what D3D9_Pixel_History.py mirrors to know where the clears and copies write
  const D3DRECT ClearRects[2] = {{20, 20, 40, 40}, {320, 20, 340, 40}};
  const D3DVIEWPORT9 ClearViewport = {50, 15, 40, 30, 0.0f, 1.0f};
  const RECT ClearScissor = {55, 0, 400, 300};
  const RECT FillRect = {360, 20, 380, 40};
  const RECT StretchDest = {320, 20, 340, 40};
  const POINT UpdateDest = {25, 25};

  // as on the other APIs, which count fragments in 8 bits of stencil: past that the last one stands
  // for the rest
  static constexpr size_t MaxFragments = 255;

  struct State
  {
    IDirect3DVertexShader9 *vs = NULL;
    IDirect3DPixelShader9 *ps = NULL;
    // the vertex shader's major version, for the native run's coverage queries
    int vsModel = 3;
    DWORD cull = D3DCULL_CCW;
    BOOL zenable = TRUE;
    DWORD zfunc = D3DCMP_ALWAYS;
    BOOL zwrite = TRUE;
    BOOL stencil = FALSE;
    DWORD stencilFunc = D3DCMP_ALWAYS;
    DWORD ref = 0x55;
    DWORD readMask = 0xff;
    DWORD writeMask = 0xff;
    DWORD stencilFailOp = D3DSTENCILOP_KEEP;
    DWORD stencilPassOp = D3DSTENCILOP_REPLACE;
    DWORD colourWrite = 0xf;
    // the alpha test is GREATER than 0x80
    BOOL alphaTest = FALSE;
    BOOL twoSided = FALSE;
    DWORD ccwStencilFunc = D3DCMP_ALWAYS;
    DWORD clipPlanes = 0;
    DWORD sampleMask = ~0U;
    // SRCALPHA, INVSRCALPHA
    BOOL blend = FALSE;
    BOOL pointSprite = FALSE;
    float pointSize = 1.0f;
  };

  // which of the draws a batch has
  enum class DrawSet
  {
    // D3D11_Pixel_History's draws, D3D9's writes, tests and fragments
    All,
    // the clear, D3D9's tests and the fragments that don't need a depth stencil (multisampled)
    Tests,
    // the clear and the fragments that don't need a depth stencil, for each format and target
    Formats,
    // the clears and the draws that use the depth stencil, for each depth stencil format
    Depth,
  };

  struct Batch
  {
    std::string name;
    DrawSet draws = DrawSet::All;
    // the colour target: a texture's level, a cube face or a surface, of this format
    D3DFORMAT format = D3DFMT_A8R8G8B8;
    std::string formatName = "A8R8G8B8";
    UINT bpp = 4;
    IDirect3DTexture9Ptr colTex;
    IDirect3DCubeTexture9Ptr colCube;
    IDirect3DSurface9Ptr col;
    UINT mip = 0, slice = 0;
    // another level or face of the same texture, written by events that aren't the target's
    IDirect3DSurface9Ptr other;
    // the depth stencil: an INTZ texture's level (sampled to read it natively), or a surface
    // (read with the depth test)
    D3DFORMAT depthFormat = D3DFMT_UNKNOWN;
    std::string depthName = "-";
    IDirect3DTexture9Ptr depthTex;
    IDirect3DSurface9Ptr depth;
    UINT depthBits = 0;
    bool stencil = false;
    // a scratch depth stencil of the same format for shader outputs' depth
    IDirect3DTexture9Ptr outDepthTex;
    IDirect3DSurface9Ptr outDepth;
    // 4x multisampled
    bool msaa = false;
    // sRGB writes on
    bool srgb = false;
    // reading the colour target natively: a system memory texture of its format (some formats
    // have no system memory surfaces), and a single sampled target to resolve into
    IDirect3DTexture9Ptr sysTex;
    IDirect3DSurface9Ptr sys, resolve;
  };

  // The stages of the pipeline turned on in order to see why a draw's fragments fail, as pixel
  // history does: none (whether the draw rasterises anything at the pixel), then culling, user
  // clip planes, the scissor test, the sample mask, the pixel shader with the alpha test, the depth
  // test and the stencil test
  static constexpr int NumStages = 8;
  enum
  {
    Stage_Rasterise,
    Stage_Cull,
    Stage_ClipPlanes,
    Stage_Scissor,
    Stage_SampleMask,
    Stage_Shader,
    Stage_Depth,
    Stage_Stencil,
  };

  // One fragment of a draw at a probe, natively: one per primitive that reaches the pixel shader
  // there, in the order the GPU draws them
  struct FragValue
  {
    // its primitive, in its instance
    UINT prim = 0;
    // passed, or why it failed
    enum
    {
      Passed,
      Discarded,
      DepthFailed,
      StencilFailed,
    } result = Passed;
    // what the shader output, unless it was discarded: colour, and depth as the depth stencil
    // stores it
    float out[4] = {};
    float outDepth = -1.0f;
    // on multisampled targets the output is read single sampled, at the pixel centre: there's
    // none for a fragment that doesn't cover it, or with a sample mask
    bool hasOut = true;
    // what the shader output with the alpha test off too, unless texkill discarded it: what
    // debugging the fragment gives
    bool hasDebugOut = false;
    float debugOut[4] = {};
    // the pixel after it: the colour target's bytes, in hex
    std::string raw;
    float depth = -1.0f;
    int stencil = -1;
  };

  // one probe's values before the batch or after an event, natively
  struct ProbeValue
  {
    // 1 or 0 for draws, -1 for the rest
    int covered = -1;
    // for draws, the samples left with the stages up to each on
    DWORD stages[NumStages] = {};
    // the colour target's bytes, in hex
    std::string raw;
    float depth = -1.0f;
    int stencil = -1;
    // for draws, the fragments
    std::vector<FragValue> frags;
    // whether there were more than MaxFragments, and the last of frags stands for the rest
    bool capped = false;
  };

  struct Record
  {
    std::string batch;
    std::string marker;
    std::string kind;
    // whether a draw has depth or stencil on, and so writes the depth stencil
    bool depthUsed = false;
    ProbeValue probes[NumProbes];
    // for batch starts, the batch's targets (WriteReference's B line)
    std::string info;
  };

  std::vector<Record> records;
  bool recording = false;
  // the native run's queries and shader outputs with the alpha test off
  bool noAlphaTest = false;
  std::string curMarker;
  State cur;
  Batch *curBatch = NULL;

  // The batch's steps so far, when recording: state changes and events, which the native run
  // repeats from the batch's start to have the targets as they were before a draw
  std::vector<std::function<void()>> steps;

  IDirect3DVertexShader9Ptr quadVS;
  IDirect3DPixelShader9Ptr whitePS2, whitePS3, depthPS, bitPS, depthOutPS;
  IDirect3DVertexDeclaration9Ptr quadDecl;
  IDirect3DQuery9Ptr occlusion;
  IDirect3DStateBlock9Ptr saved;
  IDirect3DSurface9Ptr depthRT, depthSys, stencilRT, stencilSys;
  // shader outputs: a float target (the batch has a scratch depth stencil for their depth)
  IDirect3DSurface9Ptr outRT, outSys;

  void Marker(const std::string &name)
  {
    setMarker(name);
    curMarker = name;
  }

  // a state change of the batch, kept to be repeated
  void Do(const std::function<void()> &fn)
  {
    if(recording)
      steps.push_back(fn);
    fn();
  }

  void ReplaySteps()
  {
    for(const std::function<void()> &fn : steps)
      fn();
  }

  void ApplyState(const State &s)
  {
    cur = s;
    const bool hasDepth = curBatch && curBatch->depth;
    dev->SetVertexShader(s.vs);
    dev->SetPixelShader(s.ps);
    dev->SetRenderState(D3DRS_CULLMODE, s.cull);
    dev->SetRenderState(D3DRS_ZENABLE, hasDepth && s.zenable ? D3DZB_TRUE : D3DZB_FALSE);
    dev->SetRenderState(D3DRS_ZFUNC, s.zfunc);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, s.zwrite);
    // only where the depth stencil has stencil
    const bool hasStencil = curBatch && curBatch->stencil;
    dev->SetRenderState(D3DRS_STENCILENABLE, hasStencil && s.stencil);
    dev->SetRenderState(D3DRS_STENCILFUNC, s.stencilFunc);
    dev->SetRenderState(D3DRS_STENCILREF, s.ref);
    dev->SetRenderState(D3DRS_STENCILMASK, s.readMask);
    dev->SetRenderState(D3DRS_STENCILWRITEMASK, s.writeMask);
    dev->SetRenderState(D3DRS_STENCILFAIL, s.stencilFailOp);
    dev->SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
    dev->SetRenderState(D3DRS_STENCILPASS, s.stencilPassOp);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, s.colourWrite);
    dev->SetRenderState(D3DRS_ALPHATESTENABLE, s.alphaTest);
    dev->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
    dev->SetRenderState(D3DRS_ALPHAREF, 0x80);
    dev->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, hasStencil && s.twoSided);
    dev->SetRenderState(D3DRS_CCW_STENCILFUNC, s.ccwStencilFunc);
    dev->SetRenderState(D3DRS_CCW_STENCILFAIL, D3DSTENCILOP_KEEP);
    dev->SetRenderState(D3DRS_CCW_STENCILZFAIL, D3DSTENCILOP_KEEP);
    dev->SetRenderState(D3DRS_CCW_STENCILPASS, D3DSTENCILOP_REPLACE);
    dev->SetRenderState(D3DRS_CLIPPLANEENABLE, s.clipPlanes);
    dev->SetRenderState(D3DRS_MULTISAMPLEMASK, s.sampleMask);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, s.blend);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    dev->SetRenderState(D3DRS_POINTSPRITEENABLE, s.pointSprite);
    dev->SetRenderState(D3DRS_POINTSCALEENABLE, FALSE);
    DWORD size = 0;
    memcpy(&size, &s.pointSize, sizeof(size));
    dev->SetRenderState(D3DRS_POINTSIZE, size);
  }

  void SetState(const State &s)
  {
    Do([this, s]() { ApplyState(s); });
  }

  // What draw leaves at a probe natively with the stages of the pipeline up to stage turned on, as
  // pixel history's queries do. Nothing is written.
  DWORD Query(const std::function<void()> &draw, int vsModel, int probe, int stage)
  {
    saved->Capture();

    DWORD cull = 0, clipPlanes = 0, sampleMask = 0, alphaTest = 0, zenable = 0, stencil = 0,
          twoSided = 0;
    dev->GetRenderState(D3DRS_CULLMODE, &cull);
    dev->GetRenderState(D3DRS_CLIPPLANEENABLE, &clipPlanes);
    dev->GetRenderState(D3DRS_MULTISAMPLEMASK, &sampleMask);
    dev->GetRenderState(D3DRS_ALPHATESTENABLE, &alphaTest);
    dev->GetRenderState(D3DRS_ZENABLE, &zenable);
    dev->GetRenderState(D3DRS_STENCILENABLE, &stencil);
    dev->GetRenderState(D3DRS_TWOSIDEDSTENCILMODE, &twoSided);
    IDirect3DPixelShader9Ptr ps;
    dev->GetPixelShader(&ps);

    const int px = Probes[probe][0], py = Probes[probe][1];
    const RECT rect = {px, py, px + 1, py + 1};

    IDirect3DPixelShader9 *white = vsModel >= 3 ? whitePS3 : whitePS2;
    dev->SetPixelShader(stage >= Stage_Shader ? ps.GetInterfacePtr() : white);
    dev->SetRenderState(D3DRS_ALPHATESTENABLE,
                        stage >= Stage_Shader && !noAlphaTest ? alphaTest : FALSE);
    dev->SetRenderState(D3DRS_CULLMODE, stage >= Stage_Cull ? cull : D3DCULL_NONE);
    dev->SetRenderState(D3DRS_CLIPPLANEENABLE, stage >= Stage_ClipPlanes ? clipPlanes : 0);
    dev->SetRenderState(D3DRS_MULTISAMPLEMASK, stage >= Stage_SampleMask ? sampleMask : ~0U);
    dev->SetRenderState(D3DRS_ZENABLE, stage >= Stage_Depth ? zenable : D3DZB_FALSE);
    dev->SetRenderState(D3DRS_STENCILENABLE, stage >= Stage_Stencil ? stencil : FALSE);
    dev->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, stage >= Stage_Stencil ? twoSided : FALSE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_STENCILWRITEMASK, 0);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
    dev->SetScissorRect(&rect);

    occlusion->Issue(D3DISSUE_BEGIN);
    draw();
    occlusion->Issue(D3DISSUE_END);

    DWORD samples = 0;
    while(occlusion->GetData(&samples, sizeof(samples), D3DGETDATA_FLUSH) == S_FALSE)
    {
    }

    saved->Apply();
    return samples;
  }

  // What a draw leaves at a probe natively, with the stages of the pipeline up to each turned on
  // (NumStages): pixel history's queries. Nothing is written.
  void Stages(const std::function<void()> &draw, int vsModel, int probe, DWORD out[NumStages])
  {
    DWORD scissorTest = 0;
    dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissorTest);
    RECT scissor = {};
    dev->GetScissorRect(&scissor);

    const int px = Probes[probe][0], py = Probes[probe][1];
    // the scissor test, with the pixel's own rect
    const bool inScissor = !scissorTest || (px >= scissor.left && px < scissor.right &&
                                            py >= scissor.top && py < scissor.bottom);

    for(int s = 0; s < NumStages; s++)
    {
      if((s > 0 && out[s - 1] == 0) || (s >= Stage_Scissor && !inScissor))
        out[s] = 0;
      else
        out[s] = Query(draw, vsModel, probe, s);
    }
  }

  void DrawQuad()
  {
    const float quad[4][4] = {
        {-1.0f, 1.0f, 0.5f, 1.0f},
        {1.0f, 1.0f, 0.5f, 1.0f},
        {-1.0f, -1.0f, 0.5f, 1.0f},
        {1.0f, -1.0f, 0.5f, 1.0f},
    };
    dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
  }

  // the state that reading back draws with
  void ReadState()
  {
    dev->SetVertexShader(quadVS);
    dev->SetVertexDeclaration(quadDecl);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xf);
    dev->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    dev->SetRenderState(D3DRS_STENCILWRITEMASK, 0);
    dev->SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
    dev->SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
    dev->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
    dev->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, FALSE);
    dev->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
    dev->SetRenderState(D3DRS_MULTISAMPLEMASK, ~0U);
    for(DWORD i = 1; i < 4; i++)
      dev->SetRenderTarget(i, NULL);
  }

  // an INTZ depth stencil's depth at the probes, sampled. Call with ReadState set.
  void ReadDepth(IDirect3DTexture9 * tex, float out[NumProbes])
  {
    dev->SetRenderTarget(0, depthRT);
    dev->SetDepthStencilSurface(NULL);
    dev->SetPixelShader(depthPS);
    const float invSize[4] = {1.0f / screenWidth, 1.0f / screenHeight, 0.0f, 0.0f};
    dev->SetPixelShaderConstantF(0, invSize, 1);
    dev->SetTexture(0, tex);
    dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    DrawQuad();
    dev->SetTexture(0, NULL);

    dev->EndScene();
    CHECK_HR(dev->GetRenderTargetData(depthRT, depthSys));
    D3DLOCKED_RECT depth = {};
    CHECK_HR(depthSys->LockRect(&depth, NULL, D3DLOCK_READONLY));
    for(int p = 0; p < NumProbes; p++)
      memcpy(&out[p], (const byte *)depth.pBits + Probes[p][1] * depth.Pitch + Probes[p][0] * 4,
             sizeof(float));
    depthSys->UnlockRect();
    dev->BeginScene();
  }

  // A depth stencil that can't be sampled (D16, D24S8, D24X8 surfaces): its depth at a probe, found
  // with the depth test. Level l of n bits is drawn with oDepth = depth(l) = (l + (l >= 2^(n-1) ?
  // 1 : 0)) * 2^-n, which lands on level l on this GPU (d3d9_depth.cpp), and the largest l that
  // passes LESSEQUAL is the stored level, bit by bit. Returns l / (2^n - 1). Call with ReadState
  // set. On the INTZ depth stencils this is checked against sampling them (CrossCheckDepth).
  float BisectDepth(IDirect3DSurface9 * ds, UINT bits, int probe)
  {
    dev->SetRenderTarget(0, stencilRT);
    dev->SetDepthStencilSurface(ds);
    dev->SetPixelShader(depthOutPS);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
    dev->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    dev->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    const RECT rect = {Probes[probe][0], Probes[probe][1], Probes[probe][0] + 1,
                       Probes[probe][1] + 1};
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
    dev->SetScissorRect(&rect);

    uint32_t lo = 0;
    for(int b = int(bits) - 1; b >= 0; b--)
    {
      const uint32_t l = lo | (1U << b);
      const double d = double(l + (l >= (1U << (bits - 1)) ? 1 : 0)) / double(1ULL << bits);
      const float c[4] = {float(d), 0.0f, 0.0f, 0.0f};
      dev->SetPixelShaderConstantF(0, c, 1);
      occlusion->Issue(D3DISSUE_BEGIN);
      DrawQuad();
      occlusion->Issue(D3DISSUE_END);
      DWORD samples = 0;
      while(occlusion->GetData(&samples, sizeof(samples), D3DGETDATA_FLUSH) == S_FALSE)
      {
      }
      if(samples > 0)
        lo = l;
    }

    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xf);
    dev->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    return float(double(lo) / double((1ULL << bits) - 1));
  }

  // A depth stencil's depth at the probes (or only one): sampled for INTZ textures, found with the
  // depth test otherwise. Call with ReadState set.
  void ReadDepths(IDirect3DSurface9 * ds, IDirect3DTexture9 * tex, int only, float out[NumProbes])
  {
    if(tex)
    {
      ReadDepth(tex, out);
      return;
    }
    for(int p = 0; p < NumProbes; p++)
      out[p] = (only < 0 || p == only) ? BisectDepth(ds, curBatch->depthBits, p) : -1.0f;
  }

  // Natively, the depth test's bisection reads what sampling an INTZ depth stencil does
  void CrossCheckDepth()
  {
    saved->Capture();
    IDirect3DSurface9Ptr rt[4], ds;
    for(DWORD i = 0; i < 4; i++)
      dev->GetRenderTarget(i, &rt[i]);
    dev->GetDepthStencilSurface(&ds);
    ReadState();

    float sampled[NumProbes];
    ReadDepth(curBatch->depthTex, sampled);
    int differ = 0;
    for(int p = 0; p < NumProbes; p++)
    {
      const float bisected = BisectDepth(curBatch->depth, curBatch->depthBits, p);
      if(bisected != sampled[p])
      {
        TEST_ERROR("%s (%d, %d): the depth test finds depth %.9g, sampling the INTZ texture %.9g",
                   curBatch->name.c_str(), Probes[p][0], Probes[p][1], bisected, sampled[p]);
        differ++;
      }
    }
    TEST_LOG("%s: the depth test finds the depth sampling finds at %d of %d probes",
             curBatch->name.c_str(), NumProbes - differ, NumProbes);

    for(DWORD i = 0; i < 4; i++)
      dev->SetRenderTarget(i, rt[i]);
    dev->SetDepthStencilSurface(ds);
    saved->Apply();
  }

  // the probes' values now, natively
  void ReadProbes(ProbeValue out[NumProbes])
  {
    saved->Capture();
    IDirect3DSurface9Ptr rt[4], ds;
    for(DWORD i = 0; i < 4; i++)
      dev->GetRenderTarget(i, &rt[i]);
    dev->GetDepthStencilSurface(&ds);

    ReadState();

    const bool hasDepth = curBatch->depth;
    if(curBatch->stencil)
    {
      // stencil a bit at a time: the bit's value, added up where the stencil test passes
      dev->SetRenderTarget(0, stencilRT);
      dev->SetDepthStencilSurface(curBatch->depth);
      dev->Clear(0, NULL, D3DCLEAR_TARGET, 0, 1.0f, 0);
      dev->SetPixelShader(bitPS);
      dev->SetRenderState(D3DRS_STENCILENABLE, TRUE);
      dev->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
      dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
      dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
      dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
      dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
      for(int b = 0; b < 8; b++)
      {
        const float bit[4] = {float(1 << b) / 255.0f, 0.0f, 0.0f, 0.0f};
        dev->SetPixelShaderConstantF(0, bit, 1);
        dev->SetRenderState(D3DRS_STENCILREF, 1 << b);
        dev->SetRenderState(D3DRS_STENCILMASK, 1 << b);
        DrawQuad();
      }
      dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
      dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    }
    if(hasDepth)
    {
      float depths[NumProbes];
      ReadDepths(curBatch->depth, curBatch->depthTex, -1, depths);
      for(int p = 0; p < NumProbes; p++)
        out[p].depth = depths[p];
    }

    dev->EndScene();

    // a multisampled target resolved
    IDirect3DSurface9 *colour = curBatch->col;
    if(curBatch->msaa)
    {
      CHECK_HR(dev->StretchRect(curBatch->col, NULL, curBatch->resolve, NULL, D3DTEXF_NONE));
      colour = curBatch->resolve;
    }
    CHECK_HR(dev->GetRenderTargetData(colour, curBatch->sys));
    if(curBatch->stencil)
      CHECK_HR(dev->GetRenderTargetData(stencilRT, stencilSys));

    D3DLOCKED_RECT locked = {}, stencil = {};
    CHECK_HR(curBatch->sys->LockRect(&locked, NULL, D3DLOCK_READONLY));
    if(curBatch->stencil)
      CHECK_HR(stencilSys->LockRect(&stencil, NULL, D3DLOCK_READONLY));
    for(int p = 0; p < NumProbes; p++)
    {
      const int x = Probes[p][0], y = Probes[p][1];
      // the bytes as they're stored
      const byte *c = (const byte *)locked.pBits + y * locked.Pitch + x * curBatch->bpp;
      out[p].raw.clear();
      for(UINT i = 0; i < curBatch->bpp; i++)
      {
        char hex[3];
        snprintf(hex, sizeof(hex), "%02x", c[i]);
        out[p].raw += hex;
      }
      if(curBatch->stencil)
      {
        const byte *s = (const byte *)stencil.pBits + y * stencil.Pitch + x * 4;
        out[p].stencil = s[2];
      }
    }
    curBatch->sys->UnlockRect();
    if(curBatch->stencil)
      stencilSys->UnlockRect();

    dev->BeginScene();

    // the targets first, since setting render target 0 resets the viewport and scissor rect
    for(DWORD i = 0; i < 4; i++)
      dev->SetRenderTarget(i, rt[i]);
    dev->SetDepthStencilSurface(ds);
    saved->Apply();
  }

  // What each (probe, primitives) in draws outputs, natively: the draw's first n primitives drawn
  // to a float target with blending off, colour writes on and the depth test ALWAYS writing a
  // scratch depth stencil of the batch's format, scissored to the probe. The pixel shader's output
  // there is the last fragment's that it didn't discard. The batch's targets aren't touched. On a
  // multisampled batch the float target is single sampled, so it's the output at the pixel centre:
  // valid only if the last primitive covers it (the count there grows with it), and without a
  // sample mask, which moves the shader to a sample (6.6's probe).
  struct Float4
  {
    float v[4];
  };

  void ShaderOutputs(const std::function<void(UINT)> &prefix,
                     const std::vector<std::pair<int, UINT>> &draws, Float4 *out, float *outDepths,
                     std::vector<bool> &valid)
  {
    valid.resize(draws.size());
    saved->Capture();
    IDirect3DSurface9Ptr rt[4], ds;
    for(DWORD i = 0; i < 4; i++)
      dev->GetRenderTarget(i, &rt[i]);
    dev->GetDepthStencilSurface(&ds);
    D3DVIEWPORT9 vp = {};
    dev->GetViewport(&vp);
    DWORD sampleMask = ~0U;
    dev->GetRenderState(D3DRS_MULTISAMPLEMASK, &sampleMask);

    const bool hasDepth = curBatch->depth;
    dev->SetRenderTarget(0, outRT);
    dev->SetDepthStencilSurface(hasDepth ? curBatch->outDepth.GetInterfacePtr() : NULL);
    dev->SetViewport(&vp);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xf);
    dev->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    if(noAlphaTest)
      dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_ZENABLE, hasDepth ? D3DZB_TRUE : D3DZB_FALSE);
    dev->SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    dev->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, FALSE);
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);

    // one at a time, since a probe can have several
    for(size_t i = 0; i < draws.size(); i++)
    {
      const int p = draws[i].first;
      const UINT n = draws[i].second;
      const RECT rect = {Probes[p][0], Probes[p][1], Probes[p][0] + 1, Probes[p][1] + 1};
      dev->SetScissorRect(&rect);

      valid[i] = true;
      if(curBatch->msaa)
      {
        DWORD centre[2] = {};
        for(UINT k = 0; k < 2; k++)
        {
          if(n - 1 + k == 0)
            continue;
          occlusion->Issue(D3DISSUE_BEGIN);
          prefix(n - 1 + k);
          occlusion->Issue(D3DISSUE_END);
          while(occlusion->GetData(&centre[k], sizeof(DWORD), D3DGETDATA_FLUSH) == S_FALSE)
          {
          }
        }
        valid[i] = centre[1] > centre[0] && (sampleMask & 0xf) == 0xf;
      }
      else
      {
        prefix(n);
      }

      dev->EndScene();
      CHECK_HR(dev->GetRenderTargetData(outRT, outSys));
      D3DLOCKED_RECT locked = {};
      CHECK_HR(outSys->LockRect(&locked, NULL, D3DLOCK_READONLY));
      memcpy(out[i].v, (const byte *)locked.pBits + Probes[p][1] * locked.Pitch + Probes[p][0] * 16,
             sizeof(float) * 4);
      outSys->UnlockRect();
      dev->BeginScene();

      outDepths[i] = -1.0f;
      if(hasDepth)
      {
        IDirect3DStateBlock9Ptr drawState;
        CHECK_HR(dev->CreateStateBlock(D3DSBT_ALL, &drawState));
        ReadState();
        float depths[NumProbes];
        ReadDepths(curBatch->outDepth, curBatch->outDepthTex, p, depths);
        outDepths[i] = depths[p];
        dev->SetRenderTarget(0, outRT);
        dev->SetDepthStencilSurface(curBatch->outDepth);
        drawState->Apply();
      }
    }

    // the targets first, since setting render target 0 resets the viewport and scissor rect
    for(DWORD i = 0; i < 4; i++)
      dev->SetRenderTarget(i, rt[i]);
    dev->SetDepthStencilSurface(ds);
    saved->Apply();
  }

  static bool Compare(DWORD func, float a, float b)
  {
    switch(func)
    {
      case D3DCMP_NEVER: return false;
      case D3DCMP_LESS: return a < b;
      case D3DCMP_EQUAL: return a == b;
      case D3DCMP_LESSEQUAL: return a <= b;
      case D3DCMP_GREATER: return a > b;
      case D3DCMP_NOTEQUAL: return a != b;
      case D3DCMP_GREATEREQUAL: return a >= b;
      default: return true;
    }
  }

  // Each probe's fragments of a draw, natively, before it's issued: the primitives that reach the
  // pixel shader there (the counts of the draw's first n primitives growing), whether the shader
  // kept each, what it output, and, when there are several, the pixel after each: the batch is
  // repeated from its start and the primitives up to it drawn, scissored to the probe, inside an
  // occlusion query that says whether it passed. Then the batch is repeated once more, to be as
  // it was before the draw.
  void Fragments(const std::function<void(UINT)> &prefix, UINT total, UINT perInstance,
                 const ProbeValue before[NumProbes], ProbeValue out[NumProbes])
  {
    const int vsModel = cur.vsModel;
    const bool hasDepth = curBatch->depth;
    DWORD alphaTest = 0, zenable = 0, zfunc = 0, stencil = 0;
    dev->GetRenderState(D3DRS_ALPHATESTENABLE, &alphaTest);
    dev->GetRenderState(D3DRS_ZENABLE, &zenable);
    dev->GetRenderState(D3DRS_ZFUNC, &zfunc);
    dev->GetRenderState(D3DRS_STENCILENABLE, &stencil);
    IDirect3DPixelShader9Ptr ps;
    dev->GetPixelShader(&ps);
    const bool canDiscard = ps || alphaTest;

    // the primitives reaching each probe, the global index into the draw
    std::vector<UINT> prims[NumProbes];
    for(int p = 0; p < NumProbes; p++)
    {
      const DWORD reached = out[p].stages[Stage_SampleMask];
      DWORD last = 0;
      for(UINT n = 1; n <= total && last < reached; n++)
      {
        const DWORD c = Query([&]() { prefix(n); }, vsModel, p, Stage_SampleMask);
        if(c > last)
          prims[p].push_back(n - 1);
        last = c;
      }
      if(last != reached)
        TEST_ERROR("'%s' drawn in parts reaches (%d, %d) %u times, the whole draw %u",
                   curMarker.c_str(), Probes[p][0], Probes[p][1], last, reached);
      // the first 255, as the other APIs list them: the last has the pixel after the draw (Event)
      if(prims[p].size() > MaxFragments)
      {
        prims[p].resize(MaxFragments);
        out[p].capped = true;
      }
    }

    // what the shader kept, and output
    std::vector<std::pair<int, UINT>> outDraws;
    std::vector<bool> discarded[NumProbes];
    for(int p = 0; p < NumProbes; p++)
    {
      DWORD keptBefore = 0;
      for(size_t k = 0; k < prims[p].size(); k++)
      {
        const UINT n = prims[p][k] + 1;
        bool killed = false;
        if(canDiscard)
        {
          const DWORD kept = Query([&]() { prefix(n); }, vsModel, p, Stage_Shader);
          killed = kept == keptBefore;
          keptBefore = kept;
        }
        discarded[p].push_back(killed);
        if(!killed)
          outDraws.push_back({p, n});
      }
    }
    std::vector<Float4> outCols(outDraws.size());
    std::vector<float> outDepths(outDraws.size());
    std::vector<bool> outValid;
    if(!outDraws.empty())
      ShaderOutputs(prefix, outDraws, outCols.data(), outDepths.data(), outValid);

    // with the alpha test, what the shader output with it off too, for the fragments texkill
    // didn't discard: what debugging them gives. Without it, that's what it output.
    std::vector<std::pair<int, UINT>> debugDraws;
    std::vector<bool> killed[NumProbes];
    for(int p = 0; p < NumProbes; p++)
    {
      DWORD keptBefore = 0;
      for(size_t k = 0; k < prims[p].size(); k++)
      {
        const UINT n = prims[p][k] + 1;
        bool kill = discarded[p][k];
        if(alphaTest)
        {
          // fixed function has no texkill
          kill = false;
          if(ps)
          {
            noAlphaTest = true;
            const DWORD kept = Query([&]() { prefix(n); }, vsModel, p, Stage_Shader);
            noAlphaTest = false;
            kill = kept == keptBefore;
            keptBefore = kept;
          }
          if(!kill)
            debugDraws.push_back({p, n});
        }
        killed[p].push_back(kill);
      }
    }
    std::vector<Float4> debugCols(debugDraws.size());
    std::vector<float> debugDepths(debugDraws.size());
    std::vector<bool> debugValid;
    if(!debugDraws.empty())
    {
      noAlphaTest = true;
      ShaderOutputs(prefix, debugDraws, debugCols.data(), debugDepths.data(), debugValid);
      noAlphaTest = false;
    }

    // the pixel after each fragment, for probes with several: grouped by the primitives drawn
    std::map<UINT, std::vector<std::pair<int, size_t>>> byPrefix;
    for(int p = 0; p < NumProbes; p++)
      if(prims[p].size() > 1)
        for(size_t k = 0; k < prims[p].size(); k++)
          byPrefix[prims[p][k] + 1].push_back({p, k});

    std::vector<DWORD> passing[NumProbes];
    std::vector<ProbeValue> after[NumProbes];
    for(int p = 0; p < NumProbes; p++)
    {
      passing[p].resize(prims[p].size());
      after[p].resize(prims[p].size());
    }
    for(auto it = byPrefix.begin(); it != byPrefix.end(); ++it)
    {
      ReplaySteps();
      for(const std::pair<int, size_t> &pk : it->second)
      {
        const int p = pk.first;
        DWORD scissorTest = 0;
        RECT scissor = {};
        dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissorTest);
        dev->GetScissorRect(&scissor);
        const RECT rect = {Probes[p][0], Probes[p][1], Probes[p][0] + 1, Probes[p][1] + 1};
        dev->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
        dev->SetScissorRect(&rect);
        occlusion->Issue(D3DISSUE_BEGIN);
        prefix(it->first);
        occlusion->Issue(D3DISSUE_END);
        DWORD samples = 0;
        while(occlusion->GetData(&samples, sizeof(samples), D3DGETDATA_FLUSH) == S_FALSE)
        {
        }
        passing[p][pk.second] = samples;
        dev->SetRenderState(D3DRS_SCISSORTESTENABLE, scissorTest);
        dev->SetScissorRect(&scissor);
      }
      ProbeValue vals[NumProbes];
      ReadProbes(vals);
      for(const std::pair<int, size_t> &pk : it->second)
        after[pk.first][pk.second] = vals[pk.first];
    }
    if(!byPrefix.empty())
      ReplaySteps();

    size_t o = 0, d = 0;
    for(int p = 0; p < NumProbes; p++)
    {
      float depthBefore = before[p].depth;
      DWORD passedBefore = 0;
      for(size_t k = 0; k < prims[p].size(); k++)
      {
        FragValue f;
        f.prim = perInstance ? prims[p][k] % perInstance : prims[p][k];
        if(!discarded[p][k])
        {
          memcpy(f.out, outCols[o].v, sizeof(f.out));
          f.outDepth = outDepths[o];
          f.hasOut = outValid[o];
          o++;
        }

        if(discarded[p][k])
          f.result = FragValue::Discarded;

        // fragments on multisampled targets aren't debugged
        if(!killed[p][k] && !curBatch->msaa)
        {
          f.hasDebugOut = true;
          memcpy(f.debugOut, alphaTest ? debugCols[d++].v : f.out, sizeof(f.debugOut));
        }

        if(prims[p].size() > 1)
        {
          f.raw = after[p][k].raw;
          f.depth = after[p][k].depth;
          f.stencil = after[p][k].stencil;
          // one more passes than with the fragment before, or it failed: the depth test first
          if(!discarded[p][k] && passing[p][k] <= passedBefore)
          {
            if(zenable && hasDepth && !Compare(zfunc, f.outDepth, depthBefore))
              f.result = FragValue::DepthFailed;
            else if(stencil && hasDepth)
              f.result = FragValue::StencilFailed;
            else
              f.result = FragValue::DepthFailed;
          }
          passedBefore = passing[p][k];
          depthBefore = f.depth;
        }
        else if(!discarded[p][k])
        {
          // one fragment: the draw's own failure, and the pixel after the draw (filled in after)
          const DWORD *stages = out[p].stages;
          if(stages[Stage_Depth] == 0)
            f.result = FragValue::DepthFailed;
          else if(stages[Stage_Stencil] == 0)
            f.result = FragValue::StencilFailed;
        }
        out[p].frags.push_back(f);
      }
    }
  }

  // An event of the batch. Natively, when recording, the probes' values after it, and for draws
  // what they rasterise at each probe with each stage on, and their fragments there.
  void Event(const char *kind, const std::function<void()> &issue,
             const std::function<void(UINT)> &prefix = NULL, UINT total = 0, UINT perInstance = 0)
  {
    const bool draw = !strcmp(kind, "draw");

    Record rec;
    if(recording && draw)
    {
      for(int p = 0; p < NumProbes; p++)
      {
        Stages(issue, cur.vsModel, p, rec.probes[p].stages);
        rec.probes[p].covered = rec.probes[p].stages[0] > 0 ? 1 : 0;
      }
      Fragments(prefix, total, perInstance, records.back().probes, rec.probes);
    }

    Do(issue);

    if(!recording)
      return;

    rec.batch = curBatch->name;
    rec.marker = curMarker;
    rec.kind = kind;
    rec.depthUsed = draw && curBatch->depth && (cur.zenable || (cur.stencil && curBatch->stencil));
    ProbeValue tested[NumProbes];
    for(int p = 0; p < NumProbes; p++)
      tested[p] = rec.probes[p];
    ReadProbes(rec.probes);
    for(int p = 0; p < NumProbes; p++)
    {
      rec.probes[p].covered = tested[p].covered;
      memcpy(rec.probes[p].stages, tested[p].stages, sizeof(tested[p].stages));
      rec.probes[p].frags = tested[p].frags;
      // a draw's one fragment is the draw, and past 255 the last stands for the rest
      if(rec.probes[p].frags.size() == 1 || tested[p].capped)
      {
        rec.probes[p].frags.back().raw = rec.probes[p].raw;
        rec.probes[p].frags.back().depth = rec.probes[p].depth;
        rec.probes[p].frags.back().stencil = rec.probes[p].stencil;
      }
    }
    records.push_back(rec);
  }

  // A draw: prefix(n) draws its first n primitives, as the GPU orders them, of total, with
  // perInstance in each instance when it's instanced.
  void Draw(const std::function<void(UINT)> &prefix, UINT total, UINT perInstance = 0)
  {
    Event(
        "draw", [prefix, total]() { prefix(total); }, prefix, total, perInstance);
  }

  void WriteReference()
  {
    const std::string path = tmpPath + "/D3D9_Pixel_History_reference.txt";
    FILE *f = NULL;
    fopen_s(&f, path.c_str(), "w");
    if(!f)
    {
      TEST_ERROR("Couldn't write %s", path.c_str());
      return;
    }
    auto bits = [](float v) {
      uint32_t ret;
      memcpy(&ret, &v, sizeof(ret));
      return ret;
    };
    // B, before a batch's start: batch, colour format, depth stencil format ("-" for none),
    // samples, the target's mip and slice, whether sRGB writes are on. E: batch, marker, kind,
    // whether the draw uses depth or stencil. P: probe x, y, covered, the colour target's bytes
    // in hex as stored, depth as float bits, stencil, and for draws the samples with each stage
    // on, separated by commas ("-" for the rest). F, after a draw's P: a fragment there, its
    // primitive, result (passed, discarded, depth, stencil), shader output colour ("-" when it
    // can't be read, on multisampled targets) and depth as float bits, then the pixel after it as
    // in P, then the shader output colour with the alpha test off ("-" when texkill discarded it).
    // Batch starts have kind "start".
    const char *results[] = {"passed", "discarded", "depth", "stencil"};
    for(const Record &r : records)
    {
      if(r.kind == "start")
        fprintf(f, "B\t%s\t%s\n", r.batch.c_str(), r.info.c_str());
      fprintf(f, "E\t%s\t%s\t%s\t%d\n", r.batch.c_str(), r.marker.c_str(), r.kind.c_str(),
              r.depthUsed ? 1 : 0);
      for(int p = 0; p < NumProbes; p++)
      {
        const ProbeValue &v = r.probes[p];
        std::string stages = "-";
        if(v.covered >= 0)
        {
          stages.clear();
          for(int s = 0; s < NumStages; s++)
            stages += (s ? "," : "") + std::to_string(v.stages[s]);
        }
        fprintf(f, "P\t%d\t%d\t%d\t%s\t%08x\t%d\t%s\n", Probes[p][0], Probes[p][1], v.covered,
                v.raw.c_str(), bits(v.depth), v.stencil, stages.c_str());
        for(const FragValue &fr : v.frags)
        {
          char debugOut[64] = "-";
          if(fr.hasDebugOut)
            snprintf(debugOut, sizeof(debugOut), "%08x,%08x,%08x,%08x", bits(fr.debugOut[0]),
                     bits(fr.debugOut[1]), bits(fr.debugOut[2]), bits(fr.debugOut[3]));
          char out[64] = "-";
          if(fr.hasOut)
            snprintf(out, sizeof(out), "%08x,%08x,%08x,%08x", bits(fr.out[0]), bits(fr.out[1]),
                     bits(fr.out[2]), bits(fr.out[3]));
          fprintf(f, "F\t%u\t%s\t%s\t%08x\t%s\t%08x\t%d\t%s\n", fr.prim, results[fr.result], out,
                  bits(fr.outDepth), fr.raw.c_str(), bits(fr.depth), fr.stencil, debugOut);
        }
      }
    }
    fclose(f);
    TEST_LOG("Wrote %zu events to %s", records.size(), path.c_str());
  }

  int main()
  {
    // initialise, create window, create device, etc
    if(!Init())
      return 3;

    const D3DFORMAT INTZ = (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z');
    if(FAILED(d3d->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8,
                                     D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE, INTZ)))
    {
      TEST_ERROR("INTZ depth stencil textures aren't supported");
      return 4;
    }

    PixelHistory::init();

    // the shared vertices, then a triangle for the indexed draw with a base vertex, around (200, 40)
    std::vector<DefaultA2V> verts = PixelHistory::vb;
    const UINT indexedFirst = (UINT)verts.size();
    verts.push_back({Vec3f(-0.05f, 0.75f, 0.4f), Vec4f(0.3f, 0.6f, 0.9f, 1.0f), Vec2f()});
    verts.push_back({Vec3f(0.0f, 0.83f, 0.4f), Vec4f(0.3f, 0.6f, 0.9f, 1.0f), Vec2f()});
    verts.push_back({Vec3f(0.05f, 0.75f, 0.4f), Vec4f(0.3f, 0.6f, 0.9f, 1.0f), Vec2f()});

    // positions in clip space for the viewport below, from pixels
    auto clip = [&](float px, float py) {
      return Vec3f((px - 10.0f) / (screenWidth - 20) * 2.0f - 1.0f,
                   1.0f - (py - 10.0f) / (screenHeight - 20) * 2.0f, 0.5f);
    };

    // a 12x12 square at (l, t) as two clockwise triangles: (tl, tr, bl), (tr, br, bl)
    auto square = [&](float l, float t, Vec4f col) {
      const float r = l + 12.0f, b = t + 12.0f;
      return std::vector<DefaultA2V>{
          {clip(l, t), col, Vec2f()}, {clip(r, t), col, Vec2f()}, {clip(l, b), col, Vec2f()},
          {clip(r, t), col, Vec2f()}, {clip(r, b), col, Vec2f()}, {clip(l, b), col, Vec2f()},
      };
    };

    // the instanced fragment tests' square, in the vertex buffer: 4 instances at (302, 22), and 300
    // at (240, 46)
    const UINT instancedFirst = (UINT)verts.size();
    for(const DefaultA2V &v : square(302.0f, 22.0f, Vec4f()))
      verts.push_back(v);
    const UINT manyFirst = (UINT)verts.size();
    for(const DefaultA2V &v : square(240.0f, 46.0f, Vec4f()))
      verts.push_back(v);
    // the instance divisor's square, at (318, 62)
    const UINT divisorFirst = (UINT)verts.size();
    for(const DefaultA2V &v : square(318.0f, 62.0f, Vec4f()))
      verts.push_back(v);

    // A fan at (222, 62) around its top left corner, folded back over itself: triangle 0 (tl, tr,
    // bl) is clockwise, 1 (tl, bl, tr) counter-clockwise, so culled, and 2 (tl, tr, bl) clockwise
    // again, with other colours. So at (2, 8) into it, triangles 0 and 2 are drawn.
    const UINT fanFirst = (UINT)verts.size();
    {
      const float l = 222.0f, t = 62.0f, r = l + 12.0f, b = t + 12.0f;
      verts.push_back({clip(l, t), Vec4f(0.9f, 0.3f, 0.1f, 1.0f), Vec2f()});
      verts.push_back({clip(r, t), Vec4f(0.1f, 0.9f, 0.3f, 1.0f), Vec2f()});
      verts.push_back({clip(l, b), Vec4f(0.3f, 0.1f, 0.9f, 1.0f), Vec2f()});
      verts.push_back({clip(r, t), Vec4f(0.6f, 0.6f, 0.1f, 1.0f), Vec2f()});
      verts.push_back({clip(l, b), Vec4f(0.1f, 0.6f, 0.6f, 1.0f), Vec2f()});
    }

    IDirect3DVertexBuffer9Ptr vb = MakeVB(verts.data(), UINT(sizeof(DefaultA2V) * verts.size()));

    IDirect3DIndexBuffer9Ptr ib;
    CHECK_HR(dev->CreateIndexBuffer(sizeof(uint16_t) * 6, 0, D3DFMT_INDEX16, D3DPOOL_MANAGED, &ib,
                                    NULL));
    {
      uint16_t *idx = NULL;
      CHECK_HR(ib->Lock(0, 0, (void **)&idx, 0));
      for(uint16_t i = 0; i < 6; i++)
        idx[i] = i;
      ib->Unlock();
    }

    // 300 Instances: D3D9 instances indexed draws, with a stream of per-instance data, zeros
    const float instanceData[300][4] = {};
    IDirect3DVertexBuffer9Ptr instanceVB = MakeVB(instanceData, sizeof(instanceData));
    IDirect3DVertexDeclaration9Ptr instanceDecl;
    {
      const D3DVERTEXELEMENT9 elems[] = {
          {0, offsetof(DefaultA2V, pos), D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT,
           D3DDECLUSAGE_POSITION, 0},
          {0, offsetof(DefaultA2V, col), D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT,
           D3DDECLUSAGE_COLOR, 0},
          {0, offsetof(DefaultA2V, uv), D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT,
           D3DDECLUSAGE_TEXCOORD, 0},
          {1, 0, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 1},
          D3DDECL_END(),
      };
      CHECK_HR(dev->CreateVertexDeclaration(elems, &instanceDecl));
    }

    // the instanced fragment tests' colours, half transparent, which the shader reads
    float layerColours[300][4];
    for(int i = 0; i < 300; i++)
    {
      layerColours[i][0] = float(i % 7) / 6.0f;
      layerColours[i][1] = float(i % 5) / 4.0f;
      layerColours[i][2] = float(i % 3) / 2.0f;
      layerColours[i][3] = 0.5f;
    }
    IDirect3DVertexBuffer9Ptr layerVB = MakeVB(layerColours, sizeof(layerColours));

    IDirect3DVertexShader9Ptr vs = CreateVS(Compile(common + vertex, "main", "vs_3_0"));
    IDirect3DPixelShader9Ptr ps = CreatePS(Compile(common + pixel, "main", "ps_3_0"));
    IDirect3DVertexShader9Ptr vs2 = CreateVS(Compile(vertex2, "main", "vs_2_0"));

    IDirect3DPixelShader9Ptr plainPS = CreatePS(Compile(plainPixel, "main", "ps_3_0"));
    IDirect3DVertexShader9Ptr killVS = CreateVS(Compile(killVertex, "main", "vs_2_0"));
    IDirect3DPixelShader9Ptr killPS20 = CreatePS(Compile(killPixel20, "main", "ps_2_0"));
    IDirect3DVertexShader9Ptr instVS = CreateVS(Compile(instVertex, "main", "vs_3_0"));
    IDirect3DVertexShader9Ptr instancesVS =
        CreateVS(Compile(common + instancesVertex, "main", "vs_3_0"));
    IDirect3DPixelShader9Ptr samplePS = CreatePS(Compile(common + samplePixel, "main", "ps_3_0"));
    IDirect3DPixelShader9Ptr killPS11;
    {
      // the compiler doesn't make ps_1_x any more
      HMODULE d3dcompiler = LoadLibraryA("d3dcompiler_47.dll");
      pD3DAssemble assemble =
          d3dcompiler ? (pD3DAssemble)GetProcAddress(d3dcompiler, "D3DAssemble") : NULL;
      ID3DBlobPtr code, errors;
      if(!assemble || FAILED(assemble(killPixel11Asm.c_str(), killPixel11Asm.size(), NULL, NULL,
                                      NULL, 0, &code, &errors)))
      {
        TEST_ERROR("Couldn't assemble the ps_1_1 shader: %s",
                   errors ? (const char *)errors->GetBufferPointer() : "no D3DAssemble");
        return 5;
      }
      CHECK_HR(dev->CreatePixelShader((const DWORD *)code->GetBufferPointer(), &killPS11));
    }

    quadVS = CreateVS(Compile(quadVertex, "main", "vs_3_0"));
    whitePS2 = CreatePS(Compile(whitePixel, "main", "ps_2_0"));
    whitePS3 = CreatePS(Compile(whitePixel, "main", "ps_3_0"));
    depthPS = CreatePS(Compile(depthPixel, "main", "ps_3_0"));
    bitPS = CreatePS(Compile(bitPixel, "main", "ps_3_0"));
    depthOutPS = CreatePS(Compile(depthOutPixel, "main", "ps_3_0"));
    {
      const D3DVERTEXELEMENT9 elems[] = {
          {0, 0, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
          D3DDECL_END(),
      };
      CHECK_HR(dev->CreateVertexDeclaration(elems, &quadDecl));
    }

    // only the native run reads anything back
    if(!rdoc)
    {
      CHECK_HR(dev->CreateQuery(D3DQUERYTYPE_OCCLUSION, &occlusion));
      CHECK_HR(dev->CreateStateBlock(D3DSBT_ALL, &saved));
      CHECK_HR(dev->CreateRenderTarget(screenWidth, screenHeight, D3DFMT_R32F, D3DMULTISAMPLE_NONE,
                                       0, FALSE, &depthRT, NULL));
      CHECK_HR(dev->CreateOffscreenPlainSurface(screenWidth, screenHeight, D3DFMT_R32F,
                                                D3DPOOL_SYSTEMMEM, &depthSys, NULL));
      CHECK_HR(dev->CreateRenderTarget(screenWidth, screenHeight, D3DFMT_A8R8G8B8,
                                       D3DMULTISAMPLE_NONE, 0, FALSE, &stencilRT, NULL));
      CHECK_HR(dev->CreateOffscreenPlainSurface(screenWidth, screenHeight, D3DFMT_A8R8G8B8,
                                                D3DPOOL_SYSTEMMEM, &stencilSys, NULL));
      CHECK_HR(dev->CreateRenderTarget(screenWidth, screenHeight, D3DFMT_A32B32G32R32F,
                                       D3DMULTISAMPLE_NONE, 0, FALSE, &outRT, NULL));
      CHECK_HR(dev->CreateOffscreenPlainSurface(screenWidth, screenHeight, D3DFMT_A32B32G32R32F,
                                                D3DPOOL_SYSTEMMEM, &outSys, NULL));
    }

    // the sources of the copies: yellow for StretchRect, magenta for UpdateSurface
    IDirect3DSurface9Ptr stretchSrc;
    CHECK_HR(dev->CreateRenderTarget(32, 32, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE,
                                     &stretchSrc, NULL));
    CHECK_HR(dev->ColorFill(stretchSrc, NULL, D3DCOLOR_ARGB(255, 230, 220, 20)));
    IDirect3DSurface9Ptr updateSrc;
    CHECK_HR(dev->CreateOffscreenPlainSurface(10, 10, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM,
                                              &updateSrc, NULL));
    {
      D3DLOCKED_RECT locked = {};
      CHECK_HR(updateSrc->LockRect(&locked, NULL, 0));
      for(int y = 0; y < 10; y++)
        for(int x = 0; x < 10; x++)
          ((uint32_t *)((byte *)locked.pBits + y * locked.Pitch))[x] =
              D3DCOLOR_ARGB(200, 210, 30, 200);
      updateSrc->UnlockRect();
    }

    // pre-transformed, around (355, 60)
    const FFVertex ffQuad[4] = {
        {340.0f, 50.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 40, 120, 250)},
        {370.0f, 50.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 40, 120, 250)},
        {340.0f, 70.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 40, 120, 250)},
        {370.0f, 70.0f, 0.5f, 1.0f, D3DCOLOR_ARGB(255, 40, 120, 250)},
    };

    std::vector<Batch> batches;

    auto supported = [&](DWORD usage, D3DRESOURCETYPE type, D3DFORMAT fmt) {
      return SUCCEEDED(d3d->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8,
                                              usage, type, fmt));
    };

    // the batch's colour target as a screen sized texture's level 0
    auto colourTexture = [&](Batch &batch) {
      CHECK_HR(dev->CreateTexture(screenWidth, screenHeight, 1, D3DUSAGE_RENDERTARGET, batch.format,
                                  D3DPOOL_DEFAULT, &batch.colTex, NULL));
      CHECK_HR(batch.colTex->GetSurfaceLevel(0, &batch.col));
    };

    // the batch's depth stencil: INTZ as a texture, the others as surfaces
    auto depthStencil = [&](Batch &batch, D3DFORMAT fmt, const char *name, UINT bits, bool stencil) {
      batch.depthFormat = fmt;
      batch.depthName = name;
      batch.depthBits = bits;
      batch.stencil = stencil;
      if(fmt == INTZ)
      {
        CHECK_HR(dev->CreateTexture(screenWidth, screenHeight, 1, D3DUSAGE_DEPTHSTENCIL, INTZ,
                                    D3DPOOL_DEFAULT, &batch.depthTex, NULL));
        CHECK_HR(batch.depthTex->GetSurfaceLevel(0, &batch.depth));
      }
      else
      {
        CHECK_HR(dev->CreateDepthStencilSurface(screenWidth, screenHeight, fmt, D3DMULTISAMPLE_NONE,
                                                0, FALSE, &batch.depth, NULL));
      }
    };

    // what the native run reads the batch with, then the batch added
    auto addBatch = [&](Batch &batch) {
      if(!rdoc)
      {
        D3DSURFACE_DESC desc = {};
        batch.col->GetDesc(&desc);
        // a system memory texture, since A8, L8 and L16 have no system memory surfaces
        CHECK_HR(dev->CreateTexture(desc.Width, desc.Height, 1, 0, batch.format, D3DPOOL_SYSTEMMEM,
                                    &batch.sysTex, NULL));
        CHECK_HR(batch.sysTex->GetSurfaceLevel(0, &batch.sys));
        if(batch.msaa)
          CHECK_HR(dev->CreateRenderTarget(desc.Width, desc.Height, batch.format,
                                           D3DMULTISAMPLE_NONE, 0, FALSE, &batch.resolve, NULL));
        if(batch.depthTex)
        {
          CHECK_HR(dev->CreateTexture(screenWidth, screenHeight, 1, D3DUSAGE_DEPTHSTENCIL, INTZ,
                                      D3DPOOL_DEFAULT, &batch.outDepthTex, NULL));
          CHECK_HR(batch.outDepthTex->GetSurfaceLevel(0, &batch.outDepth));
        }
        else if(batch.depth)
        {
          CHECK_HR(dev->CreateDepthStencilSurface(screenWidth, screenHeight, batch.depthFormat,
                                                  D3DMULTISAMPLE_NONE, 0, FALSE, &batch.outDepth,
                                                  NULL));
        }
      }
      batches.push_back(batch);
    };

    for(int b = 0; b < 2; b++)
    {
      Batch batch;
      batch.name = b == 0 ? "Basic" : "Colour Only";
      colourTexture(batch);
      if(b == 0)
        depthStencil(batch, INTZ, "INTZ", 24, true);
      addBatch(batch);
    }
    if(SUCCEEDED(d3d->CheckDeviceMultiSampleType(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_A8R8G8B8,
                                                 TRUE, D3DMULTISAMPLE_4_SAMPLES, NULL)))
    {
      Batch batch;
      batch.name = "Multisampled";
      batch.draws = DrawSet::Tests;
      batch.msaa = true;
      CHECK_HR(dev->CreateRenderTarget(screenWidth, screenHeight, D3DFMT_A8R8G8B8,
                                       D3DMULTISAMPLE_4_SAMPLES, 0, FALSE, &batch.col, NULL));
      addBatch(batch);
    }
    else
    {
      TEST_WARN("4x multisampled A8R8G8B8 isn't supported, leaving out the multisampled batch");
    }

    // the other render target formats (A8R8G8B8 is the batches' above)
    struct Fmt
    {
      D3DFORMAT format;
      const char *name;
      UINT bpp;
    };
    const Fmt formats[] = {
        {D3DFMT_X8R8G8B8, "X8R8G8B8", 4},
        {D3DFMT_R5G6B5, "R5G6B5", 2},
        {D3DFMT_X1R5G5B5, "X1R5G5B5", 2},
        {D3DFMT_A2R10G10B10, "A2R10G10B10", 4},
        {D3DFMT_A2B10G10R10, "A2B10G10R10", 4},
        {D3DFMT_A16B16G16R16, "A16B16G16R16", 8},
        {D3DFMT_G16R16, "G16R16", 4},
        {D3DFMT_R16F, "R16F", 2},
        {D3DFMT_G16R16F, "G16R16F", 4},
        {D3DFMT_A16B16G16R16F, "A16B16G16R16F", 8},
        {D3DFMT_R32F, "R32F", 4},
        {D3DFMT_G32R32F, "G32R32F", 8},
        {D3DFMT_A32B32G32R32F, "A32B32G32R32F", 16},
        {D3DFMT_A8, "A8", 1},
        {D3DFMT_L8, "L8", 1},
        {D3DFMT_L16, "L16", 2},
    };
    for(const Fmt &f : formats)
    {
      if(!supported(D3DUSAGE_RENDERTARGET | D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING,
                    D3DRTYPE_TEXTURE, f.format))
      {
        TEST_WARN("%s isn't a render target texture with blending here, leaving out its batch",
                  f.name);
        continue;
      }
      Batch batch;
      batch.name = std::string("Format ") + f.name;
      batch.draws = DrawSet::Formats;
      batch.format = f.format;
      batch.formatName = f.name;
      batch.bpp = f.bpp;
      colourTexture(batch);
      addBatch(batch);
    }

    // a mip level: level 1 of a texture twice the size, so it's the same size as the others
    {
      Batch batch;
      batch.name = "Mip Level 1";
      batch.draws = DrawSet::Formats;
      CHECK_HR(dev->CreateTexture(screenWidth * 2, screenHeight * 2, 2, D3DUSAGE_RENDERTARGET,
                                  D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &batch.colTex, NULL));
      CHECK_HR(batch.colTex->GetSurfaceLevel(1, &batch.col));
      CHECK_HR(batch.colTex->GetSurfaceLevel(0, &batch.other));
      batch.mip = 1;
      addBatch(batch);
    }

    // a cube face, -Y, with +X written too
    {
      Batch batch;
      batch.name = "Cube Face";
      batch.draws = DrawSet::Formats;
      CHECK_HR(dev->CreateCubeTexture(std::max(screenWidth, screenHeight), 1, D3DUSAGE_RENDERTARGET,
                                      D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &batch.colCube, NULL));
      CHECK_HR(batch.colCube->GetCubeMapSurface(D3DCUBEMAP_FACE_NEGATIVE_Y, 0, &batch.col));
      CHECK_HR(batch.colCube->GetCubeMapSurface(D3DCUBEMAP_FACE_POSITIVE_X, 0, &batch.other));
      batch.slice = D3DCUBEMAP_FACE_NEGATIVE_Y;
      addBatch(batch);
    }

    // sRGB writes
    if(supported(D3DUSAGE_RENDERTARGET | D3DUSAGE_QUERY_SRGBWRITE, D3DRTYPE_TEXTURE, D3DFMT_A8R8G8B8))
    {
      Batch batch;
      batch.name = "sRGB Writes";
      batch.draws = DrawSet::Formats;
      batch.srgb = true;
      colourTexture(batch);
      addBatch(batch);
    }
    else
    {
      TEST_WARN("sRGB writes to A8R8G8B8 aren't supported, leaving out their batch");
    }

    // the depth stencil formats (INTZ is the basic batch's)
    struct DepthFmt
    {
      D3DFORMAT format;
      const char *name;
      UINT bits;
      bool stencil;
    };
    for(const DepthFmt &d :
        {DepthFmt{D3DFMT_D16, "D16", 16, false}, DepthFmt{D3DFMT_D24S8, "D24S8", 24, true},
         DepthFmt{D3DFMT_D24X8, "D24X8", 24, false}})
    {
      if(!supported(D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_SURFACE, d.format))
      {
        TEST_WARN("%s depth stencils aren't supported, leaving out their batch", d.name);
        continue;
      }
      Batch batch;
      batch.name = std::string("Depth ") + d.name;
      batch.draws = DrawSet::Depth;
      colourTexture(batch);
      depthStencil(batch, d.format, d.name, d.bits, d.stencil);
      addBatch(batch);
    }

    // The failure tests' draws: per column, a square that fails at y 262 to 274 and one that
    // passes at y 276 to 288. Clockwise, so front facing, or the failing one counter-clockwise.
    auto testSquares = [&](int column, Vec4f failCol, Vec4f passCol, bool failCCW) {
      std::vector<DefaultA2V> ret;
      const float l = 20.0f + 20.0f * column;
      const float r = l + 12.0f;
      for(int sq = 0; sq < 2; sq++)
      {
        const float t = sq == 0 ? 262.0f : 276.0f, b = t + 12.0f;
        const Vec4f col = sq == 0 ? failCol : passCol;
        Vec3f tl = clip(l, t), tr = clip(r, t), bl = clip(l, b), br = clip(r, b);
        if(sq == 0 && failCCW)
        {
          std::swap(tr, bl);
        }
        // tl tr bl, tr br bl clockwise; with tr and bl swapped both are counter-clockwise
        ret.push_back({tl, col, Vec2f()});
        ret.push_back({tr, col, Vec2f()});
        ret.push_back({bl, col, Vec2f()});
        ret.push_back({tr, col, Vec2f()});
        ret.push_back({br, col, Vec2f()});
        ret.push_back({bl, col, Vec2f()});
      }
      return ret;
    };
    const Vec4f orange(0.9f, 0.5f, 0.1f, 1.0f);
    const Vec4f alphaFail(0.2f, 0.7f, 0.9f, 0.25f), alphaPass(0.2f, 0.7f, 0.9f, 0.75f);
    const std::vector<DefaultA2V> alphaSquares = testSquares(1, alphaFail, alphaPass, false);
    const std::vector<DefaultA2V> kill11Squares = testSquares(2, alphaFail, alphaPass, false);
    const std::vector<DefaultA2V> kill20Squares = testSquares(3, alphaFail, alphaPass, false);
    const std::vector<DefaultA2V> twoSidedSquares = testSquares(4, orange, orange, true);
    const std::vector<DefaultA2V> clipSquares = testSquares(5, orange, orange, false);
    const std::vector<DefaultA2V> mask0Squares = testSquares(6, orange, orange, false);
    const std::vector<DefaultA2V> mask5Squares = testSquares(7, orange, orange, false);

    // the fixed function alpha test, pre-transformed: squares at (l, t) with these alphas
    auto ffSquares = [&](float l, std::vector<std::pair<float, D3DCOLOR>> tops) {
      std::vector<FFVertex> ret;
      for(const std::pair<float, D3DCOLOR> &sq : tops)
      {
        const float r = l + 12.0f, t = sq.first, b = t + 12.0f;
        const FFVertex tl = {l, t, 0.5f, 1.0f, sq.second}, tr = {r, t, 0.5f, 1.0f, sq.second},
                       bl = {l, b, 0.5f, 1.0f, sq.second}, br = {r, b, 0.5f, 1.0f, sq.second};
        ret.insert(ret.end(), {tl, tr, bl, tr, br, bl});
      }
      return ret;
    };
    // in column 0
    const std::vector<FFVertex> ffAlpha =
        ffSquares(20.0f, {
                             {262.0f, D3DCOLOR_ARGB(0x40, 250, 200, 40)},
                             {276.0f, D3DCOLOR_ARGB(0xC0, 250, 200, 40)},
                         });

    // The fragment tests, all stacked at one place each
    auto layers = [&](float l, std::vector<Vec4f> cols) {
      std::vector<DefaultA2V> ret;
      for(const Vec4f &c : cols)
      {
        std::vector<DefaultA2V> s = square(l, 22.0f, c);
        ret.insert(ret.end(), s.begin(), s.end());
      }
      return ret;
    };
    const Vec4f halfRed(1.0f, 0.0f, 0.0f, 0.5f), halfGreen(0.0f, 1.0f, 0.0f, 0.5f),
        halfBlue(0.0f, 0.0f, 1.0f, 0.5f);
    const std::vector<DefaultA2V> blendLayers = layers(222.0f, {halfRed, halfGreen, halfBlue});
    const std::vector<DefaultA2V> stencilLayers =
        layers(238.0f, {Vec4f(1, 0, 0, 1), Vec4f(0, 1, 0, 1), Vec4f(0, 0, 1, 1)});
    // texkill where alpha is below 0.5
    const std::vector<DefaultA2V> discardLayers =
        layers(254.0f, {Vec4f(1, 0, 0, 0.75f), Vec4f(0, 1, 0, 0.25f), Vec4f(0, 0, 1, 0.75f),
                        Vec4f(1, 1, 0, 0.25f)});
    const std::vector<FFVertex> alphaLayers =
        ffSquares(270.0f, {
                              {22.0f, D3DCOLOR_ARGB(0xC0, 250, 40, 40)},
                              {22.0f, D3DCOLOR_ARGB(0x40, 40, 250, 40)},
                              {22.0f, D3DCOLOR_ARGB(0xC0, 40, 40, 250)},
                          });
    // A strip folded back over itself at (286, 22): triangle 0 (tl, tr, bl) and 1 (tr, bl, br,
    // wound as (bl, tr, br)) make the square; 2 (bl, br, tl) faces away; 3 (br, tl, bl, wound as
    // (tl, br, bl)) faces forwards again, over the bottom left half. So at (2, 8) into it,
    // triangles 0 and 3 are drawn, and 3 is an odd one of the strip.
    std::vector<DefaultA2V> foldedStrip;
    {
      const float l = 286.0f, t = 22.0f, r = l + 12.0f, b = t + 12.0f;
      const Vec4f red(0.9f, 0.2f, 0.2f, 1.0f), blue(0.2f, 0.2f, 0.9f, 1.0f);
      foldedStrip = {
          {clip(l, t), red, Vec2f()}, {clip(r, t), red, Vec2f()},  {clip(l, b), red, Vec2f()},
          {clip(r, b), red, Vec2f()}, {clip(l, t), blue, Vec2f()}, {clip(l, b), blue, Vec2f()},
      };
    }

    // The topologies, at y 62 to 74, probed at (2, 8) into their columns. D3D9's pixel centres are
    // at whole coordinates, so lines at y + 0.25 cross the probe's row, and points 0.2 from a
    // pixel's centre cover it.
    auto topVert = [&](float px, float py, Vec4f col) {
      return DefaultA2V{clip(px, py), col, Vec2f()};
    };
    const Vec4f red(0.9f, 0.2f, 0.2f, 1.0f), green(0.2f, 0.9f, 0.2f, 1.0f),
        blue(0.2f, 0.2f, 0.9f, 1.0f), white(0.9f, 0.9f, 0.9f, 1.0f);
    // at (238, 62): lines 0, 2 and 3 (backwards) cross the probe, 1 is below it
    const std::vector<DefaultA2V> lineList = {
        topVert(238.0f, 70.25f, red),   topVert(250.0f, 70.25f, red),
        topVert(238.0f, 74.25f, green), topVert(250.0f, 74.25f, green),
        topVert(238.0f, 70.25f, blue),  topVert(250.0f, 70.25f, white),
        topVert(250.0f, 70.25f, white), topVert(238.0f, 70.25f, blue),
    };
    // at (254, 62): lines 0 and 3 cross the probe, 1 and 2 go down and back to its left
    const std::vector<DefaultA2V> lineStrip = {
        topVert(254.0f, 70.25f, red),  topVert(266.0f, 70.25f, green),
        topVert(258.0f, 74.25f, blue), topVert(254.0f, 70.25f, white),
        topVert(266.0f, 70.25f, red),
    };
    // at (270, 62), the probe (272, 70): points 0, 2 and 3 cover it, 1 is to its right
    const std::vector<DefaultA2V> pointList = {
        topVert(272.2f, 70.2f, red),
        topVert(276.2f, 70.2f, green),
        topVert(272.2f, 70.2f, blue),
        topVert(272.2f, 70.2f, white),
    };
    // at (286, 62), the probe (288, 70): 6 pixel sprites, of which 0, 2 and 3 cover it
    const std::vector<DefaultA2V> spriteList = {
        topVert(289.2f, 70.2f, red),
        topVert(296.2f, 66.2f, green),
        topVert(287.2f, 69.2f, blue),
        topVert(290.2f, 71.2f, white),
    };
    // at (302, 62): three blended squares of 4 corners each, indexed as two triangles each, the
    // first of which covers the probe
    std::vector<DefaultA2V> indexedUPVerts;
    std::vector<uint16_t> indexedUPIdx;
    for(const Vec4f &c : {Vec4f(1, 0, 0, 0.5f), Vec4f(0, 1, 0, 0.5f), Vec4f(0, 0, 1, 0.5f)})
    {
      const uint16_t first = (uint16_t)indexedUPVerts.size();
      const float l = 302.0f, t = 62.0f, r = l + 12.0f, b = t + 12.0f;
      indexedUPVerts.push_back(topVert(l, t, c));
      indexedUPVerts.push_back(topVert(r, t, c));
      indexedUPVerts.push_back(topVert(l, b, c));
      indexedUPVerts.push_back(topVert(r, b, c));
      for(int i : {0, 1, 2, 1, 3, 2})
        indexedUPIdx.push_back(uint16_t(first + i));
    }
    // at (334, 62): the alpha test with a pixel shader, alphas 0.75, 0.25, 0.75
    const std::vector<DefaultA2V> alphaShaderLayers = [&]() {
      std::vector<DefaultA2V> ret;
      for(const Vec4f &c : {Vec4f(0.9f, 0.3f, 0.3f, 0.75f), Vec4f(0.3f, 0.9f, 0.3f, 0.25f),
                            Vec4f(0.3f, 0.3f, 0.9f, 0.75f)})
      {
        std::vector<DefaultA2V> sq = square(334.0f, 62.0f, c);
        ret.insert(ret.end(), sq.begin(), sq.end());
      }
      return ret;
    }();

    // at (318, 22), the probe (320, 30): three blended squares, the middle one from x 320.1, so
    // that on a 4x target it covers two of the probe's samples (at x + 0.125 and x + 0.375) but not
    // its centre, and on single sampled ones nothing there
    const std::vector<DefaultA2V> partialLayers = [&]() {
      std::vector<DefaultA2V> ret;
      const float lefts[] = {318.0f, 320.1f, 318.0f};
      const Vec4f cols[] = {Vec4f(0.9f, 0.3f, 0.3f, 0.5f), Vec4f(0.3f, 0.9f, 0.3f, 0.5f),
                            Vec4f(0.3f, 0.3f, 0.9f, 0.5f)};
      for(int i = 0; i < 3; i++)
      {
        std::vector<DefaultA2V> sq = square(lefts[i], 22.0f, cols[i]);
        ret.insert(ret.end(), sq.begin(), sq.end());
      }
      return ret;
    }();

    // -y + d >= 0 keeps clip space y <= d, the pixels below y = 275, so it clips column 5's top
    // square
    const float clipPlane[4] = {0.0f, -1.0f, 0.0f,
                                1.0f - (275.0f - 10.0f) / (screenHeight - 20) * 2.0f};

    // D3D11_Pixel_History's states
    State base;
    base.vs = vs;
    base.ps = ps;

    State depthWriteState = base;

    State depthEqualState = base;
    depthEqualState.zwrite = FALSE;
    depthEqualState.zfunc = D3DCMP_EQUAL;

    State scissorState = base;
    scissorState.zwrite = FALSE;
    scissorState.zenable = FALSE;

    State stencilRefState = scissorState;
    stencilRefState.ref = 0x67;

    State stencilMaskState = scissorState;
    stencilMaskState.readMask = 0;
    stencilMaskState.writeMask = 0;

    State depthState = base;
    depthState.zfunc = D3DCMP_LESSEQUAL;

    State stencilWriteState = depthState;
    stencilWriteState.stencil = TRUE;

    State backgroundState = depthState;

    State noPsState = depthState;
    noPsState.vs = vs2;
    noPsState.ps = NULL;
    noPsState.vsModel = 2;
    noPsState.stencil = TRUE;
    noPsState.ref = 0x33;

    State basicState = depthState;
    basicState.stencil = TRUE;
    basicState.stencilFunc = D3DCMP_GREATER;

    State colourMaskState = depthState;
    colourMaskState.colourWrite = D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN;

    State cullFrontState = depthState;
    cullFrontState.cull = D3DCULL_CW;

    State sampleColourState = depthState;
    sampleColourState.ps = samplePS;

    State instancesState = depthWriteState;
    instancesState.vs = instancesVS;

    // fixed function vertex and pixel processing
    State ffState = depthState;
    ffState.vs = NULL;
    ffState.ps = NULL;
    ffState.vsModel = 0;

    // the failure tests: no depth test, so only what's tested fails
    State testState = scissorState;
    testState.ps = plainPS;

    State alphaFFState = ffState;
    alphaFFState.zenable = FALSE;
    alphaFFState.zwrite = FALSE;
    alphaFFState.alphaTest = TRUE;

    State alphaState = testState;
    alphaState.alphaTest = TRUE;

    State kill11State = testState;
    kill11State.vs = killVS;
    kill11State.ps = killPS11;
    kill11State.vsModel = 2;

    State kill20State = kill11State;
    kill20State.ps = killPS20;

    // back faces fail
    State twoSidedState = testState;
    twoSidedState.cull = D3DCULL_NONE;
    twoSidedState.stencil = TRUE;
    twoSidedState.twoSided = TRUE;
    twoSidedState.ccwStencilFunc = D3DCMP_NEVER;

    State clipState = testState;
    clipState.clipPlanes = D3DCLIPPLANE0;

    // on single sampled targets the mask does nothing
    State mask0State = testState;
    mask0State.sampleMask = 0;

    State mask5State = testState;
    mask5State.sampleMask = 0x5;

    // the fragment tests
    State blendState = testState;
    blendState.blend = TRUE;

    // stencil EQUAL 1, incrementing whether it passes or fails: the first layer fails (0), the
    // second passes (1), the third fails (2)
    State stencilLayerState = testState;
    stencilLayerState.stencil = TRUE;
    stencilLayerState.stencilFunc = D3DCMP_EQUAL;
    stencilLayerState.ref = 1;
    stencilLayerState.stencilFailOp = D3DSTENCILOP_INCRSAT;
    stencilLayerState.stencilPassOp = D3DSTENCILOP_INCRSAT;

    State instanceState = blendState;
    instanceState.vs = instVS;

    // the topologies, culling counter-clockwise triangles
    State spriteState = testState;
    spriteState.pointSprite = TRUE;
    spriteState.pointSize = 6.0f;

    // the first n primitives of draws
    auto upPrefix = [&](const std::vector<DefaultA2V> &v) {
      return [&v, this](UINT n) {
        dev->SetVertexDeclaration(defaultDecl);
        dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, n, v.data(), sizeof(DefaultA2V));
      };
    };
    auto ffPrefix = [&](const std::vector<FFVertex> &v) {
      return [&v, this](UINT n) {
        dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
        dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, n, v.data(), sizeof(FFVertex));
      };
    };
    auto listPrefix = [&](const PixelHistory::draw &d) {
      return [&d, &vb, this](UINT n) {
        dev->SetVertexDeclaration(defaultDecl);
        dev->SetStreamSource(0, vb, 0, sizeof(DefaultA2V));
        dev->DrawPrimitive(D3DPT_TRIANGLELIST, d.first, n);
      };
    };
    // instances of a square with instance data in stream 1: whole instances, then the first prims
    // of the next one alone with stream 1 moved on to it, as the GPU orders them
    // with each instance's data used by divisor instances
    auto instancedPrefix = [&](UINT first, IDirect3DVertexBuffer9Ptr &instData, UINT primsPerInst,
                               UINT divisor) {
      return [first, &instData, primsPerInst, divisor, &vb, &ib, &instanceDecl, this](UINT n) {
        dev->SetVertexDeclaration(instanceDecl);
        dev->SetStreamSource(0, vb, 0, sizeof(DefaultA2V));
        dev->SetIndices(ib);
        const UINT whole = n / primsPerInst, rest = n % primsPerInst;
        if(whole > 0)
        {
          dev->SetStreamSource(1, instData, 0, sizeof(float) * 4);
          dev->SetStreamSourceFreq(0, D3DSTREAMSOURCE_INDEXEDDATA | whole);
          dev->SetStreamSourceFreq(1, UINT(D3DSTREAMSOURCE_INSTANCEDATA | divisor));
          dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, first, 0, 3 * primsPerInst, 0, primsPerInst);
        }
        if(rest > 0)
        {
          dev->SetStreamSource(1, instData, (whole / divisor) * sizeof(float) * 4, sizeof(float) * 4);
          dev->SetStreamSourceFreq(0, D3DSTREAMSOURCE_INDEXEDDATA | 1);
          dev->SetStreamSourceFreq(1, UINT(D3DSTREAMSOURCE_INSTANCEDATA | divisor));
          dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, first, 0, 3 * primsPerInst, 0, rest);
        }
        dev->SetStreamSourceFreq(0, 1);
        dev->SetStreamSourceFreq(1, 1);
        dev->SetStreamSource(1, NULL, 0, 0);
      };
    };

    const D3DVIEWPORT9 viewport = {10,   10,  (DWORD)screenWidth - 20, (DWORD)screenHeight - 20,
                                   0.0f, 1.0f};
    const RECT scissor = {0, 0, screenWidth, screenHeight};
    const RECT scissorPass = {95, 245, 115, 253};
    const RECT scissorFail = {95, 245, 103, 253};

    while(Running())
    {
      // the third frame natively, when every frame starts from the one before
      recording = !rdoc && curFrame == 2;
      records.clear();

      dev->BeginScene();

      for(Batch &b : batches)
      {
        curBatch = &b;
        steps.clear();

        pushMarker("Batch: " + b.name);

        Do([&]() {
          dev->SetRenderTarget(0, b.col);
          dev->SetDepthStencilSurface(b.depth);
          dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
          dev->SetRenderState(D3DRS_LIGHTING, FALSE);
          dev->SetRenderState(D3DRS_SRGBWRITEENABLE, b.srgb);
          dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
          dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
          dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
          dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
        });

        if(recording)
        {
          Record start;
          start.batch = b.name;
          start.marker = "";
          start.kind = "start";
          start.info = b.formatName + "\t" + b.depthName + "\t" + (b.msaa ? "4" : "1") + "\t" +
                       std::to_string(b.mip) + "\t" + std::to_string(b.slice) + "\t" +
                       (b.srgb ? "1" : "0");
          ReadProbes(start.probes);
          records.push_back(start);
        }

        // D3D11 clears the render target and the depth stencil separately
        Marker("Begin RenderPass");
        Event("clear", [&]() {
          dev->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_COLORVALUE(0.2f, 0.2f, 0.2f, 1.0f), 1.0f, 0);
        });
        if(b.depth)
          Event("clear", [&]() {
            dev->Clear(0, NULL, D3DCLEAR_ZBUFFER | (b.stencil ? D3DCLEAR_STENCIL : 0), 0, 1.0f, 0);
          });

        Do([&]() {
          dev->SetViewport(&viewport);
          dev->SetScissorRect(&scissor);
          dev->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
          dev->SetClipPlane(0, clipPlane);
        });

        // D3D11_Pixel_History's draws and D3D9's writes
        if(b.draws == DrawSet::All)
        {
          pushMarker("Setup");
          {
            Marker("Depth Write");
            SetState(depthWriteState);
            Draw(listPrefix(PixelHistory::DepthWrite), PixelHistory::DepthWrite.count / 3);

            Marker("Depth Equal Setup");
            Draw(listPrefix(PixelHistory::DepthEqualSetup), PixelHistory::DepthEqualSetup.count / 3);

            Marker("Unbound Shader");
            SetState(noPsState);
            Draw(listPrefix(PixelHistory::UnboundPS), PixelHistory::UnboundPS.count / 3);

            Marker("Stencil Write");
            SetState(stencilWriteState);
            Draw(listPrefix(PixelHistory::StencilWrite), PixelHistory::StencilWrite.count / 3);

            Marker("Background");
            SetState(backgroundState);
            Draw(listPrefix(PixelHistory::Background), PixelHistory::Background.count / 3);

            Marker("Cull Front");
            SetState(cullFrontState);
            Draw(listPrefix(PixelHistory::CullFront), PixelHistory::CullFront.count / 3);

            // D3D9 has no depth bounds test
          }
          popMarker();

          pushMarker("Stress Test");
          {
            pushMarker("Lots of Drawcalls");
            {
              Marker("300 Draws");
              SetState(depthWriteState);
              for(int d = 0; d < 300; ++d)
                Draw(listPrefix(PixelHistory::Draws300), PixelHistory::Draws300.count / 3);
            }
            popMarker();

            Marker("300 Instances");
            SetState(instancesState);
            Draw(
                [&](UINT n) {
                  dev->SetVertexDeclaration(instanceDecl);
                  dev->SetStreamSource(0, vb, 0, sizeof(DefaultA2V));
                  dev->SetStreamSource(1, instanceVB, 0, sizeof(float) * 4);
                  dev->SetStreamSourceFreq(0, D3DSTREAMSOURCE_INDEXEDDATA | n);
                  dev->SetStreamSourceFreq(1, UINT(D3DSTREAMSOURCE_INSTANCEDATA | 1));
                  dev->SetIndices(ib);
                  dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, PixelHistory::Instances300.first, 0,
                                            3, 0, 1);
                  dev->SetStreamSourceFreq(0, 1);
                  dev->SetStreamSourceFreq(1, 1);
                  dev->SetStreamSource(1, NULL, 0, 0);
                },
                300, 1);
          }
          popMarker();

          Marker("Simple Test");
          SetState(basicState);
          Draw(listPrefix(PixelHistory::MainTest), PixelHistory::MainTest.count / 3);

          SetState(scissorState);

          Marker("Scissor Fail");
          Do([&]() { dev->SetScissorRect(&scissorFail); });
          Draw(listPrefix(PixelHistory::ScissorFail), PixelHistory::ScissorFail.count / 3);

          Marker("Scissor Pass");
          Do([&]() { dev->SetScissorRect(&scissorPass); });
          Draw(listPrefix(PixelHistory::ScissorPass), PixelHistory::ScissorPass.count / 3);

          Do([&]() { dev->SetScissorRect(&scissor); });

          Marker("Stencil Ref");
          SetState(stencilRefState);
          Draw(listPrefix(PixelHistory::StencilRef), PixelHistory::StencilRef.count / 3);

          Marker("Stencil Mask");
          SetState(stencilMaskState);
          Draw(listPrefix(PixelHistory::StencilMask), PixelHistory::StencilMask.count / 3);

          Marker("Depth Test");
          SetState(depthState);
          Draw(listPrefix(PixelHistory::DepthTest), PixelHistory::DepthTest.count / 3);

          // D3D9 has no sample index, so this is drawn in sample 0's colour
          Marker("Sample Colouring");
          SetState(sampleColourState);
          Draw(listPrefix(PixelHistory::SampleColour), PixelHistory::SampleColour.count / 3);

          Marker("Depth Equal Fail");
          SetState(depthEqualState);
          Draw(listPrefix(PixelHistory::DepthEqualFail), PixelHistory::DepthEqualFail.count / 3);

          // INTZ has D24's depth
          Marker("Depth Equal Pass");
          SetState(depthEqualState);
          Draw(listPrefix(PixelHistory::DepthEqualPass24), PixelHistory::DepthEqualPass24.count / 3);

          Marker("Colour Masked");
          SetState(colourMaskState);
          Draw(listPrefix(PixelHistory::ColourMask), PixelHistory::ColourMask.count / 3);

          Marker("Overflowing");
          SetState(backgroundState);
          Draw(listPrefix(PixelHistory::OverflowingDraw), PixelHistory::OverflowingDraw.count / 3);

          Marker("Per-Fragment discarding");
          SetState(backgroundState);
          Draw(listPrefix(PixelHistory::PerFragDiscard), PixelHistory::PerFragDiscard.count / 3);

          // D3D9 has no pixel shaders without output, so no "No Output Shader"

          pushMarker("D3D9 Writes");
          {
            Marker("Clear Rects");
            Event("clear", [&]() {
              dev->Clear(2, ClearRects, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 230, 25, 25), 1.0f, 0);
            });

            Marker("Clear Viewport Scissor");
            Do([&]() {
              dev->SetViewport(&ClearViewport);
              dev->SetScissorRect(&ClearScissor);
            });
            Event("clear", [&]() {
              dev->Clear(0, NULL,
                         D3DCLEAR_TARGET | (b.depth ? D3DCLEAR_ZBUFFER : 0) |
                             (b.stencil ? D3DCLEAR_STENCIL : 0),
                         D3DCOLOR_ARGB(255, 25, 230, 25), 0.25f, 0x42);
            });
            Do([&]() {
              dev->SetViewport(&viewport);
              dev->SetScissorRect(&scissor);
            });

            Marker("ColorFill");
            Event("clear",
                  [&]() { dev->ColorFill(b.col, &FillRect, D3DCOLOR_ARGB(255, 25, 230, 230)); });

            Marker("StretchRect");
            Event("copy", [&]() {
              const RECT src = {0, 0, 20, 20};
              dev->StretchRect(stretchSrc, &src, b.col, &StretchDest, D3DTEXF_POINT);
            });

            Marker("UpdateSurface");
            Event("copy", [&]() {
              HRESULT hr = dev->UpdateSurface(updateSrc, NULL, b.col, &UpdateDest);
              if(FAILED(hr))
                TEST_ERROR("UpdateSurface into the render target failed: %x", hr);
            });

            Marker("Fixed Function");
            SetState(ffState);
            Draw(
                [&](UINT n) {
                  dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
                  dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, n, ffQuad, sizeof(FFVertex));
                },
                2);

            Marker("Indexed");
            SetState(backgroundState);
            Draw(
                [&](UINT n) {
                  dev->SetVertexDeclaration(defaultDecl);
                  dev->SetStreamSource(0, vb, 0, sizeof(DefaultA2V));
                  dev->SetIndices(ib);
                  dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, indexedFirst, 0, 3, 0, n);
                },
                1);
          }
          popMarker();
        }

        // the draws that use the depth stencil, for each format
        if(b.draws == DrawSet::Depth)
        {
          pushMarker("D3D9 Depth");
          {
            Marker("Depth Write");
            SetState(depthWriteState);
            Draw(listPrefix(PixelHistory::DepthWrite), PixelHistory::DepthWrite.count / 3);

            // it writes depth too, which 'Background' fails against: stencil is off without it
            Marker("Stencil Write");
            SetState(stencilWriteState);
            Draw(listPrefix(PixelHistory::StencilWrite), PixelHistory::StencilWrite.count / 3);

            Marker("Background");
            SetState(backgroundState);
            Draw(listPrefix(PixelHistory::Background), PixelHistory::Background.count / 3);

            Marker("Depth Test");
            SetState(depthState);
            Draw(listPrefix(PixelHistory::DepthTest), PixelHistory::DepthTest.count / 3);

            if(b.stencil)
            {
              Marker("Stencil Layers");
              SetState(stencilLayerState);
              Draw(upPrefix(stencilLayers), UINT(stencilLayers.size() / 3));

              Marker("Two Sided Stencil");
              SetState(twoSidedState);
              Draw(upPrefix(twoSidedSquares), UINT(twoSidedSquares.size() / 3));
            }

            Marker("Blend Layers");
            SetState(blendState);
            Draw(upPrefix(blendLayers), UINT(blendLayers.size() / 3));

            SetState(testState);
          }
          popMarker();
        }

        // draws that fail D3D9's tests at the top squares and pass at the bottom ones
        if(b.draws == DrawSet::All || b.draws == DrawSet::Tests)
        {
          pushMarker("D3D9 Tests");
          Marker("Alpha Test FF");
          SetState(alphaFFState);
          Draw(ffPrefix(ffAlpha), UINT(ffAlpha.size() / 3));

          Marker("Alpha Test");
          SetState(alphaState);
          Draw(upPrefix(alphaSquares), UINT(alphaSquares.size() / 3));

          Marker("Texkill ps_1_1");
          SetState(kill11State);
          Draw(upPrefix(kill11Squares), UINT(kill11Squares.size() / 3));

          Marker("Texkill ps_2_0");
          SetState(kill20State);
          Draw(upPrefix(kill20Squares), UINT(kill20Squares.size() / 3));

          Marker("Two Sided Stencil");
          SetState(twoSidedState);
          Draw(upPrefix(twoSidedSquares), UINT(twoSidedSquares.size() / 3));

          Marker("Clip Plane");
          SetState(clipState);
          Draw(upPrefix(clipSquares), UINT(clipSquares.size() / 3));

          Marker("Sample Mask 0");
          SetState(mask0State);
          Draw(upPrefix(mask0Squares), UINT(mask0Squares.size() / 3));

          Marker("Sample Mask 5");
          SetState(mask5State);
          Draw(upPrefix(mask5Squares), UINT(mask5Squares.size() / 3));

          SetState(testState);
          popMarker();
        }

        // draws with several fragments at their probes: all of them, or for each format and
        // target the ones that don't need a depth stencil
        if(b.draws != DrawSet::Depth)
        {
          const bool all = b.draws == DrawSet::All;
          pushMarker("D3D9 Fragments");
          {
            Marker("Blend Layers");
            SetState(blendState);
            Draw(upPrefix(blendLayers), UINT(blendLayers.size() / 3));

            if(all)
            {
              Marker("Stencil Layers");
              SetState(stencilLayerState);
              Draw(upPrefix(stencilLayers), UINT(stencilLayers.size() / 3));
            }

            Marker("Discard Layers");
            SetState(kill20State);
            Draw(upPrefix(discardLayers), UINT(discardLayers.size() / 3));

            if(all)
            {
              Marker("Alpha Test Layers FF");
              SetState(alphaFFState);
              Draw(ffPrefix(alphaLayers), UINT(alphaLayers.size() / 3));

              Marker("Folded Strip");
              SetState(testState);
              Draw(
                  [&](UINT n) {
                    dev->SetVertexDeclaration(defaultDecl);
                    dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, n, foldedStrip.data(),
                                         sizeof(DefaultA2V));
                  },
                  4);
            }

            Marker("Instanced Layers");
            SetState(instanceState);
            Draw(instancedPrefix(instancedFirst, layerVB, 2, 1), 4 * 2, 2);

            Marker("Partial Coverage");
            SetState(blendState);
            Draw(upPrefix(partialLayers), UINT(partialLayers.size() / 3));

            Marker("Alpha Test Layers");
            SetState(alphaState);
            Draw(upPrefix(alphaShaderLayers), UINT(alphaShaderLayers.size() / 3));
          }
          if(all)
          {
            Marker("Many Instances");
            SetState(instanceState);
            Draw(instancedPrefix(manyFirst, layerVB, 2, 1), 300 * 2, 2);

            // the topologies
            Marker("Fan");
            SetState(testState);
            Draw(
                [&](UINT n) {
                  dev->SetVertexDeclaration(defaultDecl);
                  dev->SetStreamSource(0, vb, 0, sizeof(DefaultA2V));
                  dev->DrawPrimitive(D3DPT_TRIANGLEFAN, fanFirst, n);
                },
                3);

            Marker("Line List");
            Draw(
                [&](UINT n) {
                  dev->SetVertexDeclaration(defaultDecl);
                  dev->DrawPrimitiveUP(D3DPT_LINELIST, n, lineList.data(), sizeof(DefaultA2V));
                },
                UINT(lineList.size() / 2));

            Marker("Line Strip");
            Draw(
                [&](UINT n) {
                  dev->SetVertexDeclaration(defaultDecl);
                  dev->DrawPrimitiveUP(D3DPT_LINESTRIP, n, lineStrip.data(), sizeof(DefaultA2V));
                },
                UINT(lineStrip.size() - 1));

            Marker("Point List");
            Draw(
                [&](UINT n) {
                  dev->SetVertexDeclaration(defaultDecl);
                  dev->DrawPrimitiveUP(D3DPT_POINTLIST, n, pointList.data(), sizeof(DefaultA2V));
                },
                UINT(pointList.size()));

            Marker("Point Sprites");
            SetState(spriteState);
            Draw(
                [&](UINT n) {
                  dev->SetVertexDeclaration(defaultDecl);
                  dev->DrawPrimitiveUP(D3DPT_POINTLIST, n, spriteList.data(), sizeof(DefaultA2V));
                },
                UINT(spriteList.size()));

            Marker("Indexed UP Layers");
            SetState(blendState);
            Draw(
                [&](UINT n) {
                  dev->SetVertexDeclaration(defaultDecl);
                  dev->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, UINT(indexedUPVerts.size()), n,
                                              indexedUPIdx.data(), D3DFMT_INDEX16,
                                              indexedUPVerts.data(), sizeof(DefaultA2V));
                },
                UINT(indexedUPIdx.size() / 3));

            // 6 instances, two of each colour
            Marker("Instance Divisor");
            SetState(instanceState);
            Draw(instancedPrefix(divisorFirst, layerVB, 2, 2), 6 * 2, 2);
          }
          SetState(testState);
          popMarker();
        }

        // for each format and target: a clear with rects, and for the mip level and cube face the
        // writes into a subresource, and writes to another level or face of the same texture
        if(b.draws == DrawSet::Formats)
        {
          pushMarker("D3D9 Writes");
          {
            Marker("Clear Rects");
            Event("clear", [&]() {
              dev->Clear(2, ClearRects, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 230, 25, 25), 1.0f, 0);
            });

            if(b.other)
            {
              Marker("ColorFill");
              Event("clear",
                    [&]() { dev->ColorFill(b.col, &FillRect, D3DCOLOR_ARGB(255, 25, 230, 230)); });

              Marker("StretchRect");
              Event("copy", [&]() {
                const RECT src = {0, 0, 20, 20};
                dev->StretchRect(stretchSrc, &src, b.col, &StretchDest, D3DTEXF_POINT);
              });

              Marker("UpdateSurface");
              Event("copy", [&]() {
                HRESULT hr = dev->UpdateSurface(updateSrc, NULL, b.col, &UpdateDest);
                if(FAILED(hr))
                  TEST_ERROR("UpdateSurface into the render target failed: %x", hr);
              });

              // the whole of the other subresource, which isn't the target
              Marker("Other Subresource Clear");
              Event("clear", [&]() {
                dev->SetRenderTarget(0, b.other);
                dev->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 120, 60, 200), 1.0f, 0);
                // which resets the viewport and scissor rect
                dev->SetRenderTarget(0, b.col);
                dev->SetViewport(&viewport);
                dev->SetScissorRect(&scissor);
              });

              Marker("Other Subresource Fill");
              Event("clear",
                    [&]() { dev->ColorFill(b.other, NULL, D3DCOLOR_ARGB(255, 60, 200, 120)); });
            }
          }
          popMarker();
        }

        // natively, the depth test's reads agree with sampling INTZ
        if(recording && b.depthTex)
          CrossCheckDepth();

        popMarker();
      }

      dev->EndScene();

      if(recording)
        WriteReference();

      // the basic batch on screen
      IDirect3DSurface9Ptr bb;
      dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb);
      dev->StretchRect(batches[0].col, NULL, bb, NULL, D3DTEXF_POINT);

      Present();
    }

    curBatch = NULL;

    return 0;
  }
};

REGISTER_TEST();
