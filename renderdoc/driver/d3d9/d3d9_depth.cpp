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

#include "driver/dx/official/d3dcompiler.h"
#include "driver/shaders/dxbc/dxbc_compile.h"
#include "d3d9_contents.h"
#include "d3d9_device.h"
#include "d3d9_resources.h"

// Reading depth stencils that can't be locked
// -------------------------------------------
// D3D9 can't copy a depth stencil anywhere readable, so the values are found with the depth and
// stencil tests, without changing the depth stencil:
//
// * Depth, a bisection per bit: lo[] holds each pixel's lower bound as an integer, in an R32F
//   texture. For each bit, from the top, a full-screen draw outputs oDepth = depth(lo + bit) with
//   ZFUNC LESSEQUAL and writes 1 where it passes, then a second draw adds the bit to lo there.
//   The GPU rounds the fragment's depth to one of the format's levels before comparing (and Clear
//   stores one of the levels too), so this finds the largest l whose depth(l) ends up at or below
//   the stored level. depth(l) is (l + (l >= 2^(n-1) ? 1 : 0)) * 2^-n for n depth bits, which fp32
//   computes exactly. On an RTX 4070 Ti each of the 2^24 D24 levels (and 2^16 D16 ones) has
//   exactly one l, in order, so l is the level's index. The GPU rounds d * (2^n - 1) to the
//   nearest level, near enough: l * 2^-n lands on l - l * 2^-n, which rounds to l below half way
//   and to l - 1 above it, hence the 1 added there. See DepthFormula for the formula captures
//   before version 0x3 used.
// * Stencil, a draw per bit: STENCILFUNC EQUAL with the reference and mask both the bit, writing 1
//   where it passes, then the bit is added the same way.
// * Multisampled depth stencils are read a sample at a time: D3DRS_MULTISAMPLEMASK restricts the
//   test draw to one sample of a multisampled target, which is then resolved. Only that sample can
//   be non-zero, so anything over half of 1/samples means it passed, whatever filter the resolve
//   uses.
//
// The results are stored in the depth stencil's own layout (depth in the high bits, stencil in the
// low ones), with one slice per sample. Everything is drawn on the real device and its state is
// set back afterwards.
//
// Pixel history reads one pixel at a time (ReadDepthStencilPixel): the draws are scissored to it,
// and it's copied out of lo[] with a 1x1 StretchRect, which copies R32F exactly. The targets for
// that are kept between reads. It also writes one pixel back exactly as it was read
// (WriteDepthStencilPixel), between drawing parts of a draw: a draw scissored to it outputs
// oDepth = depth(l) with ZFUNC ALWAYS, and replaces the stencil with the reference.
//
// Replay writes them back the other way round: a full-screen draw with ZFUNC ALWAYS outputs
// oDepth = depth(l), computed exactly as it was read, then stencil is drawn one bit at a time
// with STENCILPASS REPLACE and a write mask of that bit, discarding the pixels without it.
// Multisampled ones are drawn a sample at a time with D3DRS_MULTISAMPLEMASK.

namespace
{
struct DepthFormatInfo
{
  uint32_t depthBits = 0;
  uint32_t stencilBits = 0;
  // bytes per pixel in the stored layout
  uint32_t bytes = 0;
};

bool GetDepthFormatInfo(D3DFORMAT format, DepthFormatInfo &info)
{
  switch((DWORD)format)
  {
    case D3DFMT_D16:
    case MAKEFOURCC('D', 'F', '1', '6'): info = {16, 0, 2}; return true;
    case D3DFMT_D15S1: info = {15, 1, 2}; return true;
    case D3DFMT_D24S8:
    case MAKEFOURCC('I', 'N', 'T', 'Z'): info = {24, 8, 4}; return true;
    case D3DFMT_D24X8:
    case MAKEFOURCC('D', 'F', '2', '4'): info = {24, 0, 4}; return true;
    case D3DFMT_D24X4S4: info = {24, 4, 4}; return true;
    // fp32 shaders can only bisect 24 bits exactly, so D32 is read to 24 bits
    case D3DFMT_D32: info = {24, 0, 4}; return true;
    // D24FS8's depth is a 20e4 float, which isn't handled
    default: return false;
  }
}

// the depth and stencil integers in a stored value
void UnpackDepthStencil(D3DFORMAT format, uint32_t v, uint32_t &depth, uint32_t &stencil)
{
  switch((DWORD)format)
  {
    case D3DFMT_D15S1:
      depth = v >> 1;
      stencil = v & 0x1;
      return;
    case D3DFMT_D24S8:
    case MAKEFOURCC('I', 'N', 'T', 'Z'):
      depth = v >> 8;
      stencil = v & 0xFF;
      return;
    case D3DFMT_D24X4S4:
      depth = v >> 8;
      stencil = v & 0xF;
      return;
    case D3DFMT_D24X8:
    case MAKEFOURCC('D', 'F', '2', '4'):
    case D3DFMT_D32:
      depth = v >> 8;
      stencil = 0;
      return;
    default:
      depth = v;
      stencil = 0;
      return;
  }
}

// the stored value for a pixel
uint32_t PackDepthStencil(D3DFORMAT format, uint32_t depth, uint32_t stencil)
{
  switch((DWORD)format)
  {
    case D3DFMT_D15S1: return (depth << 1) | (stencil & 0x1);
    case D3DFMT_D24S8:
    case MAKEFOURCC('I', 'N', 'T', 'Z'): return (depth << 8) | (stencil & 0xFF);
    case D3DFMT_D24X8:
    case MAKEFOURCC('D', 'F', '2', '4'): return depth << 8;
    case D3DFMT_D24X4S4: return (depth << 8) | (stencil & 0xF);
    // scale the 24-bit value to 32 bits
    case D3DFMT_D32: return (depth << 8) | (depth >> 16);
    default: return depth;
  }
}

// The constants for the depth shaders' formula, depth(l) = (l + (l >= x ? y : 0)) * z, for a
// format with this many depth bits. levelIndex is the formula above. Captures before version 0x3
// stored integers read with l * fp32(1 / max) instead, and have to be written back with it. That
// one never reaches two of D24's levels, 0x600000 (a depth of 0.375) and 0xC00000, since fp32
// (1 / max) rounds up, and its l is one below the level's index for 37.5% of D24's levels. For D16
// both give the same integers.
void DepthFormula(uint32_t bits, bool levelIndex, float formula[4])
{
  if(levelIndex)
  {
    formula[0] = float(1U << (bits - 1));
    formula[1] = 1.0f;
    formula[2] = ldexpf(1.0f, -int(bits));
  }
  else
  {
    // never reached, the integers are below 2^24
    formula[0] = 33554432.0f;
    formula[1] = 0.0f;
    formula[2] = 1.0f / float((1U << bits) - 1);
  }
  formula[3] = 0.0f;
}

// c0.xy: half a pixel in clip space. D3D9's pixel centres are at integer coordinates, so a quad
// from -1 to 1 starts at the first pixel's centre, leaving out the samples before it.
const char *DepthVS = R"(
float4 halfPixel : register(c0);

float4 main(float4 pos : POSITION) : POSITION
{
  return float4(pos.xy + halfPixel.xy, pos.zw);
}
)";

// c0: x = the bit being tested, zw = 1 / size. c1: the formula (DepthFormula).
const char *DepthTestPS = R"(
sampler2D lo : register(s0);
float4 params : register(c0);
float4 formula : register(c1);

float4 main(float2 vpos : VPOS, out float depth : DEPTH) : COLOR0
{
  float l = tex2Dlod(lo, float4((vpos + 0.5f) * params.zw, 0, 0)).r + params.x;
  depth = (l + (l >= formula.x ? formula.y : 0.0f)) * formula.z;
  return 1.0f;
}
)";

const char *StencilTestPS = R"(
float4 main() : COLOR0
{
  return 1.0f;
}
)";

// c0: x = the bit to add where the test passed, y = the sample count, zw = 1 / size
const char *CombinePS = R"(
sampler2D acc : register(s0);
sampler2D passed : register(s1);
float4 params : register(c0);

float4 main(float2 vpos : VPOS) : COLOR0
{
  float2 uv = (vpos + 0.5f) * params.zw;
  float a = tex2Dlod(acc, float4(uv, 0, 0)).r;
  float p = tex2Dlod(passed, float4(uv, 0, 0)).r * params.y;
  return a + (p > 0.5f ? params.x : 0.0f);
}
)";

// c0: x = 0, zw = 1 / size. c1: the formula (DepthFormula). The depth is computed exactly as
// DepthTestPS computes it, so the same integer gives the same depth.
const char *DepthWritePS = R"(
sampler2D values : register(s0);
float4 params : register(c0);
float4 formula : register(c1);

float4 main(float2 vpos : VPOS, out float depth : DEPTH) : COLOR0
{
  float l = tex2Dlod(values, float4((vpos + 0.5f) * params.zw, 0, 0)).r + params.x;
  depth = (l + (l >= formula.x ? formula.y : 0.0f)) * formula.z;
  return 0.0f;
}
)";

// c0: x = the stencil bit being written, zw = 1 / size. Keeps the pixels that have the bit. The
// values are whole stencil values, so the 0.25 goes on before the divide: after it, a value whose
// quotient has a fraction of 0.75 or more would round up into the next bit.
const char *StencilWritePS = R"(
sampler2D values : register(s0);
float4 params : register(c0);

float4 main(float2 vpos : VPOS) : COLOR0
{
  float s = tex2Dlod(values, float4((vpos + 0.5f) * params.zw, 0, 0)).r;
  clip(fmod(floor((s + 0.25f) / params.x), 2.0f) - 0.5f);
  return 0.0f;
}
)";

// c0.x: the integer to write. c1: the formula (DepthFormula). For WriteDepthStencilPixel.
const char *DepthConstPS = R"(
float4 params : register(c0);
float4 formula : register(c1);

float4 main(out float depth : DEPTH) : COLOR0
{
  float l = params.x;
  depth = (l + (l >= formula.x ? formula.y : 0.0f)) * formula.z;
  return 0.0f;
}
)";

rdcstr CompileShader(const char *source, const char *profile, rdcarray<DWORD> &bytecode)
{
  HMODULE d3dcompiler = GetD3DCompiler();
  if(d3dcompiler == NULL)
    return "Couldn't load d3dcompiler_47.dll";

  pD3DCompile compile = (pD3DCompile)GetProcAddress(d3dcompiler, "D3DCompile");
  if(compile == NULL)
    return "Couldn't find D3DCompile";

  ID3DBlob *code = NULL, *errors = NULL;
  HRESULT hr = compile(source, strlen(source), "renderdoc_d3d9_depth", NULL, NULL, "main", profile,
                       D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);

  rdcstr ret;
  if(FAILED(hr) || code == NULL)
  {
    ret = StringFormat::Fmt("Couldn't compile the %s depth read back shader: %s", profile,
                            errors ? (const char *)errors->GetBufferPointer() : ToStr(hr).c_str());
  }
  else
  {
    bytecode.resize(code->GetBufferSize() / sizeof(DWORD));
    memcpy(bytecode.data(), code->GetBufferPointer(), bytecode.byteSize());
  }

  SAFE_RELEASE(code);
  SAFE_RELEASE(errors);
  return ret;
}

struct FullscreenVertex
{
  float x, y, z, w;
};

const FullscreenVertex FullscreenQuad[4] = {
    {-1.0f, -1.0f, 0.5f, 1.0f},
    {-1.0f, 1.0f, 0.5f, 1.0f},
    {1.0f, -1.0f, 0.5f, 1.0f},
    {1.0f, 1.0f, 0.5f, 1.0f},
};
};

bool WrappedD3DDevice9::InitDepthReadback(rdcstr &err)
{
  if(m_DepthReadback.tried)
  {
    err = m_DepthReadback.error;
    return err.empty();
  }

  m_DepthReadback.tried = true;

  D3DCAPS9 caps = {};
  m_device->GetDeviceCaps(&caps);
  if(caps.PixelShaderVersion < D3DPS_VERSION(3, 0) || caps.VertexShaderVersion < D3DVS_VERSION(3, 0))
  {
    m_DepthReadback.error = "Reading depth stencils back needs shader model 3 hardware";
    err = m_DepthReadback.error;
    return false;
  }

  rdcarray<DWORD> vs, depthPS, stencilPS, combinePS;
  err = CompileShader(DepthVS, "vs_3_0", vs);
  if(err.empty())
    err = CompileShader(DepthTestPS, "ps_3_0", depthPS);
  if(err.empty())
    err = CompileShader(StencilTestPS, "ps_3_0", stencilPS);
  if(err.empty())
    err = CompileShader(CombinePS, "ps_3_0", combinePS);

  HRESULT hr = S_OK;
  if(err.empty())
  {
    hr = m_device->CreateVertexShader(vs.data(), &m_DepthReadback.vs);
    if(SUCCEEDED(hr))
      hr = m_device->CreatePixelShader(depthPS.data(), &m_DepthReadback.depthTest);
    if(SUCCEEDED(hr))
      hr = m_device->CreatePixelShader(stencilPS.data(), &m_DepthReadback.stencilTest);
    if(SUCCEEDED(hr))
      hr = m_device->CreatePixelShader(combinePS.data(), &m_DepthReadback.combine);

    const D3DVERTEXELEMENT9 elements[] = {
        {0, 0, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
        D3DDECL_END(),
    };
    if(SUCCEEDED(hr))
      hr = m_device->CreateVertexDeclaration(elements, &m_DepthReadback.decl);

    if(FAILED(hr))
      err = StringFormat::Fmt("Couldn't create the depth read back shaders: %s", ToStr(hr).c_str());
  }

  if(!err.empty())
  {
    RDCWARN("%s", err.c_str());
    m_DepthReadback.error = err;
    m_DepthReadback.Release();
    return false;
  }

  return true;
}

void WrappedD3DDevice9::DepthReadback::Release()
{
  SAFE_RELEASE(vs);
  SAFE_RELEASE(depthTest);
  SAFE_RELEASE(stencilTest);
  SAFE_RELEASE(combine);
  SAFE_RELEASE(decl);
  SAFE_RELEASE(depthWrite);
  SAFE_RELEASE(stencilWrite);
  SAFE_RELEASE(depthConst);
  ReleasePixelTargets();
}

void WrappedD3DDevice9::DepthReadback::ReleasePixelTargets()
{
  SAFE_RELEASE(pixelLo[0]);
  SAFE_RELEASE(pixelLo[1]);
  SAFE_RELEASE(pixelPassed);
  SAFE_RELEASE(pixelOne);
  SAFE_RELEASE(pixelSysmem);
  pixelWidth = pixelHeight = 0;
}

bool WrappedD3DDevice9::InitDepthWrite(rdcstr &err)
{
  // the vertex shader and declaration are shared with reading
  if(!InitDepthReadback(err))
    return false;

  if(m_DepthReadback.triedWrite)
  {
    err = m_DepthReadback.writeError;
    return err.empty();
  }

  m_DepthReadback.triedWrite = true;

  rdcarray<DWORD> depthPS, stencilPS, constPS;
  err = CompileShader(DepthWritePS, "ps_3_0", depthPS);
  if(err.empty())
    err = CompileShader(StencilWritePS, "ps_3_0", stencilPS);
  if(err.empty())
    err = CompileShader(DepthConstPS, "ps_3_0", constPS);

  if(err.empty())
  {
    HRESULT hr = m_device->CreatePixelShader(depthPS.data(), &m_DepthReadback.depthWrite);
    if(SUCCEEDED(hr))
      hr = m_device->CreatePixelShader(stencilPS.data(), &m_DepthReadback.stencilWrite);
    if(SUCCEEDED(hr))
      hr = m_device->CreatePixelShader(constPS.data(), &m_DepthReadback.depthConst);
    if(FAILED(hr))
      err = StringFormat::Fmt("Couldn't create the depth write shaders: %s", ToStr(hr).c_str());
  }

  if(!err.empty())
  {
    RDCWARN("%s", err.c_str());
    m_DepthReadback.writeError = err;
    SAFE_RELEASE(m_DepthReadback.depthWrite);
    SAFE_RELEASE(m_DepthReadback.stencilWrite);
    SAFE_RELEASE(m_DepthReadback.depthConst);
    return false;
  }

  return true;
}

rdcstr WrappedD3DDevice9::WriteDepthStencil(IDirect3DSurface9 *ds, const D3D9SubresourceData &sub)
{
  D3DSURFACE_DESC desc = {};
  ds->GetDesc(&desc);

  DepthFormatInfo info;
  if(!GetDepthFormatInfo(desc.Format, info))
    return StringFormat::Fmt("Depth-stencil contents in %s can't be written back",
                             ToStr(desc.Format).c_str());

  if(desc.MultiSampleType == D3DMULTISAMPLE_NONMASKABLE)
    return "Depth-stencil contents with D3DMULTISAMPLE_NONMASKABLE can't be written back";

  const UINT samples = desc.MultiSampleType != D3DMULTISAMPLE_NONE ? (UINT)desc.MultiSampleType : 1;
  const UINT width = desc.Width, height = desc.Height;

  if(sub.Width != width || sub.Height != height || sub.Depth != samples ||
     sub.RowPitch < width * info.bytes ||
     sub.Data.size() < size_t(sub.RowPitch) * sub.RowCount * samples || sub.RowCount < height)
    return "The stored contents don't match the depth stencil";

  rdcstr err;
  if(!InitDepthWrite(err))
    return err;

  IDirect3DTexture9 *sysmem[2] = {}, *values[2] = {};
  IDirect3DSurface9 *colour = NULL;

  // [0] is depth, [1] stencil
  HRESULT hr = S_OK;
  for(int i = 0; i < 2 && SUCCEEDED(hr); i++)
  {
    hr = m_device->CreateTexture(width, height, 1, 0, D3DFMT_R32F, D3DPOOL_SYSTEMMEM, &sysmem[i],
                                 NULL);
    if(SUCCEEDED(hr))
      hr = m_device->CreateTexture(width, height, 1, 0, D3DFMT_R32F, D3DPOOL_DEFAULT, &values[i],
                                   NULL);
  }
  // a colour target to go with the depth stencil, nothing is written to it
  if(SUCCEEDED(hr))
    hr = m_device->CreateRenderTarget(width, height, D3DFMT_X8R8G8B8, desc.MultiSampleType,
                                      desc.MultiSampleQuality, FALSE, &colour, NULL);

  if(FAILED(hr))
    err = StringFormat::Fmt("Couldn't create the textures to write the depth stencil back: %s",
                            ToStr(hr).c_str());

  // uploads one sample's depth or stencil integers as floats
  auto upload = [&](int which, UINT sample) -> HRESULT {
    D3DLOCKED_RECT locked = {};
    HRESULT res = sysmem[which]->LockRect(0, &locked, NULL, 0);
    if(FAILED(res))
      return res;

    for(UINT y = 0; y < height; y++)
    {
      const byte *src = sub.Data.data() + (size_t(sub.RowCount) * sample + y) * sub.RowPitch;
      float *dst = (float *)((byte *)locked.pBits + y * locked.Pitch);
      for(UINT x = 0; x < width; x++)
      {
        const uint32_t v = info.bytes == 2 ? ((const uint16_t *)src)[x] : ((const uint32_t *)src)[x];
        uint32_t depth = 0, stencil = 0;
        UnpackDepthStencil(desc.Format, v, depth, stencil);
        dst[x] = float(which == 0 ? depth : stencil);
      }
    }

    sysmem[which]->UnlockRect(0);
    return m_device->UpdateTexture(sysmem[which], values[which]);
  };

  if(err.empty())
  {
    D3D9DeviceState before;
    D3D9FetchDeviceState(m_device, m_InitParams.BehaviorFlags, m_LightIndices, m_PaletteNumbers,
                         before);

    const bool ownScene = SUCCEEDED(m_device->BeginScene());

    for(DWORD i = 1; i < D3D9_NUM_RENDER_TARGETS; i++)
      if(m_RenderTargets[i])
        m_device->SetRenderTarget(i, NULL);
    for(uint32_t slot = 0; slot < D3D9_NUM_TEXTURE_SLOTS; slot++)
      if(m_Bindings.textures[slot])
        m_device->SetTexture(D3D9SlotToSampler(slot), NULL);

    m_device->SetRenderTarget(0, colour);
    m_device->SetDepthStencilSurface(ds);
    const D3DVIEWPORT9 viewport = {0, 0, width, height, 0.0f, 1.0f};
    m_device->SetViewport(&viewport);

    m_device->SetVertexShader(m_DepthReadback.vs);
    m_device->SetVertexDeclaration(m_DepthReadback.decl);
    m_device->SetStreamSourceFreq(0, 1);

    m_device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    m_device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    m_device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    m_device->SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS);
    m_device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    m_device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    m_device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
    m_device->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
    m_device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    m_device->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
    m_device->SetRenderState(D3DRS_DEPTHBIAS, 0);
    m_device->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, 0);
    m_device->SetRenderState(D3DRS_FOGENABLE, FALSE);
    m_device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    m_device->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, FALSE);
    m_device->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
    m_device->SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
    m_device->SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_REPLACE);
    m_device->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
    m_device->SetRenderState(D3DRS_STENCILREF, 0xFF);
    m_device->SetRenderState(D3DRS_STENCILMASK, 0xFF);
    m_device->SetRenderState(D3DRS_MULTISAMPLEANTIALIAS, TRUE);
    // NVIDIA's alpha to coverage switch
    m_device->SetRenderState(D3DRS_ADAPTIVETESS_Y, D3DFMT_UNKNOWN);

    m_device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    m_device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    m_device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    m_device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    m_device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    m_device->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
    m_device->SetSamplerState(0, D3DSAMP_MAXMIPLEVEL, 0);
    m_device->SetSamplerState(0, D3DSAMP_MIPMAPLODBIAS, 0);

    const float halfPixel[4] = {-1.0f / float(width), 1.0f / float(height), 0.0f, 0.0f};
    m_device->SetVertexShaderConstantF(0, halfPixel, 1);

    // the stencil bits are each set where they're stored, so everything starts at 0
    if(info.stencilBits > 0)
      m_device->Clear(0, NULL, D3DCLEAR_STENCIL, 0, 1.0f, 0);

    // older captures hold integers read with the older formula
    float formula[4];
    DepthFormula(info.depthBits, m_SectionVersion >= 0x3, formula);

    for(UINT sample = 0; sample < samples && SUCCEEDED(hr); sample++)
    {
      m_device->SetRenderState(D3DRS_MULTISAMPLEMASK, samples > 1 ? (1U << sample) : 0xFFFFFFFF);

      hr = upload(0, sample);
      if(FAILED(hr))
        break;

      const float depthParams[4] = {0.0f, 0.0f, 1.0f / float(width), 1.0f / float(height)};
      m_device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
      m_device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
      m_device->SetPixelShader(m_DepthReadback.depthWrite);
      m_device->SetPixelShaderConstantF(0, depthParams, 1);
      m_device->SetPixelShaderConstantF(1, formula, 1);
      m_device->SetTexture(0, values[0]);
      m_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, FullscreenQuad, sizeof(FullscreenVertex));

      if(info.stencilBits == 0)
        continue;

      hr = upload(1, sample);
      if(FAILED(hr))
        break;

      m_device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
      m_device->SetRenderState(D3DRS_STENCILENABLE, TRUE);
      m_device->SetPixelShader(m_DepthReadback.stencilWrite);
      m_device->SetTexture(0, values[1]);

      for(uint32_t k = 0; k < info.stencilBits; k++)
      {
        const uint32_t bit = 1U << k;
        const float stencilParams[4] = {float(bit), 0.0f, 1.0f / float(width), 1.0f / float(height)};
        m_device->SetRenderState(D3DRS_STENCILWRITEMASK, bit);
        m_device->SetPixelShaderConstantF(0, stencilParams, 1);
        m_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, FullscreenQuad, sizeof(FullscreenVertex));
      }
    }

    m_device->SetTexture(0, NULL);

    if(FAILED(hr))
      err = StringFormat::Fmt("Couldn't write the depth stencil back: %s", ToStr(hr).c_str());

    if(ownScene)
      m_device->EndScene();

    // put everything back, the targets first since setting render target 0 resets the viewport
    for(DWORD i = 0; i < D3D9_NUM_RENDER_TARGETS; i++)
      if(m_RenderTargets[i] || i == 0)
        m_device->SetRenderTarget(i, Unwrap(m_RenderTargets[i]));
    m_device->SetDepthStencilSurface(Unwrap(m_DepthStencil));

    D3D9DeviceState after;
    D3D9FetchDeviceState(m_device, m_InitParams.BehaviorFlags, m_LightIndices, m_PaletteNumbers,
                         after);
    D3D9RestoreDeviceState(m_device, before, after);
    RestoreRealBindings(before.FVF);
  }

  for(int i = 0; i < 2; i++)
  {
    SAFE_RELEASE(sysmem[i]);
    SAFE_RELEASE(values[i]);
  }
  SAFE_RELEASE(colour);

  return err;
}

rdcstr WrappedD3DDevice9::ReadDepthStencil(IDirect3DSurface9 *ds, D3D9SubresourceData &sub,
                                           rdcstr &note, const POINT *pixel)
{
  D3DSURFACE_DESC desc = {};
  ds->GetDesc(&desc);

  DepthFormatInfo info;
  if(!GetDepthFormatInfo(desc.Format, info))
    return StringFormat::Fmt("Depth-stencil contents in %s can't be read back",
                             ToStr(desc.Format).c_str());

  UINT samples = 1;
  if(desc.MultiSampleType == D3DMULTISAMPLE_NONMASKABLE)
    return "Depth-stencil contents with D3DMULTISAMPLE_NONMASKABLE can't be read back: its samples "
           "can't be drawn to one at a time";
  if(desc.MultiSampleType != D3DMULTISAMPLE_NONE)
    samples = (UINT)desc.MultiSampleType;

  // the draws' state calls would go into the state block
  if(m_Recording)
    return "Couldn't read the depth stencil back, a state block was being recorded";

  rdcstr err;
  if(!InitDepthReadback(err))
    return err;

  const UINT width = desc.Width, height = desc.Height;

  // For one pixel, the draws are scissored to it and only it is read back, through a 1x1 copy
  if(pixel && (pixel->x < 0 || pixel->y < 0 || UINT(pixel->x) >= width || UINT(pixel->y) >= height))
    return "The pixel is outside the depth stencil";
  const RECT pixelRect = pixel ? RECT{pixel->x, pixel->y, pixel->x + 1, pixel->y + 1} : RECT{};
  const UINT outWidth = pixel ? 1 : width, outHeight = pixel ? 1 : height;

  // lo[] ping-pongs between two textures, passed holds where the test passed (resolved, if
  // multisampled)
  IDirect3DTexture9 *lo[2] = {}, *passed = NULL;
  IDirect3DSurface9 *loSurf[2] = {}, *passedSurf = NULL, *msTarget = NULL, *sysmem = NULL,
                    *onePixel = NULL;

  // single pixels of single sampled depth stencils keep their targets for the next read
  DepthReadback &rb = m_DepthReadback;
  const bool keep = pixel && samples == 1;
  if(keep && (rb.pixelWidth != width || rb.pixelHeight != height))
    rb.ReleasePixelTargets();

  HRESULT hr = S_OK;
  if(keep && rb.pixelSysmem)
  {
    lo[0] = rb.pixelLo[0];
    lo[1] = rb.pixelLo[1];
    passed = rb.pixelPassed;
    onePixel = rb.pixelOne;
    sysmem = rb.pixelSysmem;
  }
  else
  {
    for(int i = 0; i < 2 && SUCCEEDED(hr); i++)
      hr = m_device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R32F,
                                   D3DPOOL_DEFAULT, &lo[i], NULL);
    if(SUCCEEDED(hr))
      hr = m_device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R32F,
                                   D3DPOOL_DEFAULT, &passed, NULL);
    if(SUCCEEDED(hr) && pixel)
      hr = m_device->CreateRenderTarget(1, 1, D3DFMT_R32F, D3DMULTISAMPLE_NONE, 0, FALSE, &onePixel,
                                        NULL);
    if(SUCCEEDED(hr))
      hr = m_device->CreateOffscreenPlainSurface(outWidth, outHeight, D3DFMT_R32F,
                                                 D3DPOOL_SYSTEMMEM, &sysmem, NULL);
    if(SUCCEEDED(hr) && keep)
    {
      // the cache holds the references from here
      rb.pixelLo[0] = lo[0];
      rb.pixelLo[1] = lo[1];
      rb.pixelPassed = passed;
      rb.pixelOne = onePixel;
      rb.pixelSysmem = sysmem;
      rb.pixelWidth = width;
      rb.pixelHeight = height;
    }
  }
  for(int i = 0; i < 2 && SUCCEEDED(hr); i++)
    hr = lo[i]->GetSurfaceLevel(0, &loSurf[i]);
  if(SUCCEEDED(hr))
    hr = passed->GetSurfaceLevel(0, &passedSurf);
  if(SUCCEEDED(hr) && samples > 1)
    hr = m_device->CreateRenderTarget(width, height, D3DFMT_R32F, desc.MultiSampleType,
                                      desc.MultiSampleQuality, FALSE, &msTarget, NULL);

  if(FAILED(hr))
    err = StringFormat::Fmt(samples > 1 ? "Couldn't create multisampled R32F targets to read the "
                                          "depth stencil back: %s"
                                        : "Couldn't create R32F targets to read the depth stencil "
                                          "back: %s",
                            ToStr(hr).c_str());

  // per sample, the depth and stencil values of each pixel
  rdcarray<uint32_t> depthValues, stencilValues;

  if(err.empty())
  {
    depthValues.resize(size_t(outWidth) * outHeight * samples);
    stencilValues.resize(size_t(outWidth) * outHeight * samples);

    D3D9DeviceState before;
    D3D9FetchDeviceState(m_device, m_InitParams.BehaviorFlags, m_LightIndices, m_PaletteNumbers,
                         before);

    // if the application is in a scene, draw in it
    const bool ownScene = SUCCEEDED(m_device->BeginScene());

    for(DWORD i = 1; i < D3D9_NUM_RENDER_TARGETS; i++)
      if(m_RenderTargets[i])
        m_device->SetRenderTarget(i, NULL);

    // the depth stencil may be a texture bound for sampling
    for(uint32_t slot = 0; slot < D3D9_NUM_TEXTURE_SLOTS; slot++)
      if(m_Bindings.textures[slot])
        m_device->SetTexture(D3D9SlotToSampler(slot), NULL);

    m_device->SetVertexShader(m_DepthReadback.vs);
    m_device->SetVertexDeclaration(m_DepthReadback.decl);
    m_device->SetStreamSourceFreq(0, 1);

    m_device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    m_device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    m_device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    m_device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    m_device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    m_device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
    m_device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    m_device->SetRenderState(D3DRS_SCISSORTESTENABLE, pixel ? TRUE : FALSE);
    m_device->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
    m_device->SetRenderState(D3DRS_DEPTHBIAS, 0);
    m_device->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, 0);
    m_device->SetRenderState(D3DRS_FOGENABLE, FALSE);
    m_device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    m_device->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, FALSE);
    m_device->SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
    m_device->SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
    m_device->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
    m_device->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
    m_device->SetRenderState(D3DRS_STENCILWRITEMASK, 0);
    m_device->SetRenderState(D3DRS_MULTISAMPLEANTIALIAS, TRUE);
    // NVIDIA's alpha to coverage switch
    m_device->SetRenderState(D3DRS_ADAPTIVETESS_Y, D3DFMT_UNKNOWN);

    for(DWORD s = 0; s < 2; s++)
    {
      m_device->SetSamplerState(s, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
      m_device->SetSamplerState(s, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
      m_device->SetSamplerState(s, D3DSAMP_MINFILTER, D3DTEXF_POINT);
      m_device->SetSamplerState(s, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
      m_device->SetSamplerState(s, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
      m_device->SetSamplerState(s, D3DSAMP_SRGBTEXTURE, FALSE);
      m_device->SetSamplerState(s, D3DSAMP_MAXMIPLEVEL, 0);
      m_device->SetSamplerState(s, D3DSAMP_MIPMAPLODBIAS, 0);
    }

    const D3DVIEWPORT9 viewport = {0, 0, width, height, 0.0f, 1.0f};
    const float halfPixel[4] = {-1.0f / float(width), 1.0f / float(height), 0.0f, 0.0f};

    // sets the render target, which resets the viewport and scissor rect, and sets them
    auto setTarget = [&](IDirect3DSurface9 *rt) {
      m_device->SetRenderTarget(0, rt);
      m_device->SetViewport(&viewport);
      if(pixel)
        m_device->SetScissorRect(&pixelRect);
    };

    // Draws the test for one sample, with whatever depth or stencil test is set up, into passed.
    // For depth tests the fragment's depth is depth(lo + bit), for this many depth bits.
    auto test = [&](bool depth, IDirect3DTexture9 *loTex, uint32_t bit, uint32_t bits, UINT sample) {
      setTarget(samples > 1 ? msTarget : passedSurf);
      m_device->SetDepthStencilSurface(ds);
      m_device->Clear(0, NULL, D3DCLEAR_TARGET, 0, 1.0f, 0);

      m_device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
      m_device->SetRenderState(D3DRS_MULTISAMPLEMASK, samples > 1 ? (1U << sample) : 0xFFFFFFFF);

      const float testParams[4] = {float(bit), 0.0f, 1.0f / float(width), 1.0f / float(height)};
      float formula[4];
      DepthFormula(bits, true, formula);
      m_device->SetVertexShaderConstantF(0, halfPixel, 1);
      m_device->SetPixelShader(depth ? m_DepthReadback.depthTest : m_DepthReadback.stencilTest);
      m_device->SetPixelShaderConstantF(0, testParams, 1);
      m_device->SetPixelShaderConstantF(1, formula, 1);
      m_device->SetTexture(0, depth ? loTex : NULL);
      m_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, FullscreenQuad, sizeof(FullscreenVertex));
      m_device->SetTexture(0, NULL);

      if(samples > 1)
        m_device->StretchRect(msTarget, pixel ? &pixelRect : NULL, passedSurf,
                              pixel ? &pixelRect : NULL, D3DTEXF_NONE);
    };

    // writes lo[from] + bit where the test passed into lo[1 - from]
    auto combine = [&](int from, uint32_t bit) {
      setTarget(loSurf[1 - from]);
      m_device->SetDepthStencilSurface(NULL);
      m_device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
      m_device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
      m_device->SetRenderState(D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF);

      const float combineParams[4] = {float(bit), float(samples), 1.0f / float(width),
                                      1.0f / float(height)};
      m_device->SetVertexShaderConstantF(0, halfPixel, 1);
      m_device->SetPixelShader(m_DepthReadback.combine);
      m_device->SetPixelShaderConstantF(0, combineParams, 1);
      m_device->SetTexture(0, lo[from]);
      m_device->SetTexture(1, passed);
      m_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, FullscreenQuad, sizeof(FullscreenVertex));
      m_device->SetTexture(0, NULL);
      m_device->SetTexture(1, NULL);
    };

    // Runs one bisection (depth) or set of stencil tests for a sample, leaving the integers in
    // lo[], and returns which one.
    auto run = [&](bool depth, uint32_t bits, UINT sample) -> int {
      int cur = 0;

      setTarget(loSurf[cur]);
      m_device->SetDepthStencilSurface(NULL);
      m_device->Clear(0, NULL, D3DCLEAR_TARGET, 0, 1.0f, 0);

      for(uint32_t k = 0; k < bits; k++)
      {
        // depth from the top bit down, stencil bits in any order
        const uint32_t bit = depth ? 1U << (bits - 1 - k) : 1U << k;

        m_device->SetRenderState(D3DRS_ZFUNC, depth ? D3DCMP_LESSEQUAL : D3DCMP_ALWAYS);
        m_device->SetRenderState(D3DRS_STENCILENABLE, depth ? FALSE : TRUE);
        m_device->SetRenderState(D3DRS_STENCILREF, bit);
        m_device->SetRenderState(D3DRS_STENCILMASK, bit);
        test(depth, lo[cur], bit, bits, sample);

        combine(cur, bit);
        cur = 1 - cur;
      }

      return cur;
    };

    // copies the integers out of lo[]
    auto readInts = [&](int cur, uint32_t *out) -> HRESULT {
      HRESULT res = S_OK;
      if(pixel)
      {
        res = m_device->StretchRect(loSurf[cur], &pixelRect, onePixel, NULL, D3DTEXF_NONE);
        if(SUCCEEDED(res))
          res = m_device->GetRenderTargetData(onePixel, sysmem);
      }
      else
      {
        res = m_device->GetRenderTargetData(loSurf[cur], sysmem);
      }
      if(FAILED(res))
        return res;

      D3DLOCKED_RECT locked = {};
      res = sysmem->LockRect(&locked, NULL, D3DLOCK_READONLY);
      if(FAILED(res))
        return res;

      for(UINT y = 0; y < outHeight; y++)
      {
        const float *row = (const float *)((const byte *)locked.pBits + y * locked.Pitch);
        for(UINT x = 0; x < outWidth; x++)
          // the values are integers up to 2^24 - 1, which fp32 holds exactly but adding 0.5 in
          // fp32 rounds the odd ones above 2^23 up
          out[y * outWidth + x] = uint32_t(double(RDCMAX(row[x], 0.0f)) + 0.5);
      }

      sysmem->UnlockRect();
      return S_OK;
    };

    for(UINT sample = 0; sample < samples && SUCCEEDED(hr); sample++)
    {
      const size_t offs = size_t(outWidth) * outHeight * sample;

      if(info.depthBits > 0)
        hr = readInts(run(true, info.depthBits, sample), depthValues.data() + offs);
      if(info.stencilBits > 0 && SUCCEEDED(hr))
        hr = readInts(run(false, info.stencilBits, sample), stencilValues.data() + offs);
    }

    if(FAILED(hr))
      err = StringFormat::Fmt("Couldn't read the depth stencil back: %s", ToStr(hr).c_str());

    if(ownScene)
      m_device->EndScene();

    // put everything back: the targets first, since setting render target 0 resets the viewport
    // and scissor rect
    for(DWORD i = 0; i < D3D9_NUM_RENDER_TARGETS; i++)
      if(m_RenderTargets[i])
        m_device->SetRenderTarget(i, Unwrap(m_RenderTargets[i]));
    m_device->SetDepthStencilSurface(Unwrap(m_DepthStencil));

    D3D9DeviceState after;
    D3D9FetchDeviceState(m_device, m_InitParams.BehaviorFlags, m_LightIndices, m_PaletteNumbers,
                         after);
    D3D9RestoreDeviceState(m_device, before, after);
    RestoreRealBindings(before.FVF);
  }

  for(int i = 0; i < 2; i++)
    SAFE_RELEASE(loSurf[i]);
  SAFE_RELEASE(passedSurf);
  SAFE_RELEASE(msTarget);
  // unless the cache holds them
  if(!keep || sysmem == NULL || rb.pixelSysmem != sysmem)
  {
    SAFE_RELEASE(lo[0]);
    SAFE_RELEASE(lo[1]);
    SAFE_RELEASE(passed);
    SAFE_RELEASE(sysmem);
    SAFE_RELEASE(onePixel);
  }

  if(!err.empty())
    return err;

  sub.Width = outWidth;
  sub.Height = outHeight;
  sub.Depth = samples;
  sub.RowPitch = outWidth * info.bytes;
  sub.RowCount = outHeight;
  sub.Data.resize(size_t(sub.RowPitch) * outHeight * samples);

  for(size_t i = 0; i < depthValues.size(); i++)
  {
    const uint32_t v = PackDepthStencil(desc.Format, depthValues[i], stencilValues[i]);
    if(info.bytes == 2)
      ((uint16_t *)sub.Data.data())[i] = (uint16_t)v;
    else
      ((uint32_t *)sub.Data.data())[i] = v;
  }

  note = "Read back with depth and stencil tests, see d3d9_depth.cpp";
  if(samples > 1)
    note += StringFormat::Fmt(". Multisampled: each of the %u slices is one sample", samples);

  return rdcstr();
}

rdcstr WrappedD3DDevice9::ReadDepthStencilPixel(IDirect3DSurface9 *ds, uint32_t x, uint32_t y,
                                                uint32_t sample, float &depth, int32_t &stencil,
                                                uint32_t *raw)
{
  depth = -1.0f;
  stencil = -1;
  uint32_t rawValue = 0;

  D3DSURFACE_DESC desc = {};
  ds->GetDesc(&desc);

  if(x >= desc.Width || y >= desc.Height)
    return "The pixel is outside the depth stencil";

  // the lockable formats are read directly
  if(desc.Format == D3DFMT_D16_LOCKABLE || desc.Format == D3DFMT_D32_LOCKABLE ||
     desc.Format == D3DFMT_D32F_LOCKABLE)
  {
    const RECT rect = {LONG(x), LONG(y), LONG(x + 1), LONG(y + 1)};
    D3DLOCKED_RECT locked = {};
    HRESULT hr = ds->LockRect(&locked, &rect, D3DLOCK_READONLY);
    if(FAILED(hr))
      return StringFormat::Fmt("Couldn't lock the depth stencil: %s", ToStr(hr).c_str());

    if(desc.Format == D3DFMT_D16_LOCKABLE)
    {
      uint16_t v;
      memcpy(&v, locked.pBits, sizeof(v));
      depth = float(double(v) / 65535.0);
      rawValue = v;
    }
    else if(desc.Format == D3DFMT_D32_LOCKABLE)
    {
      uint32_t v;
      memcpy(&v, locked.pBits, sizeof(v));
      depth = float(double(v) / 4294967295.0);
      rawValue = v;
    }
    else
    {
      memcpy(&depth, locked.pBits, sizeof(depth));
      memcpy(&rawValue, locked.pBits, sizeof(rawValue));
    }

    ds->UnlockRect();
    if(raw)
      *raw = rawValue;
    return rdcstr();
  }

  DepthFormatInfo info;
  if(!GetDepthFormatInfo(desc.Format, info))
    return StringFormat::Fmt("Depth-stencil contents in %s can't be read back",
                             ToStr(desc.Format).c_str());

  const POINT pixel = {LONG(x), LONG(y)};
  D3D9SubresourceData sub;
  rdcstr note;
  rdcstr err = ReadDepthStencil(ds, sub, note, &pixel);
  if(!err.empty())
    return err;

  // one slice per sample
  const uint32_t slice = RDCMIN(sample == ~0U ? 0U : sample, RDCMAX(1U, sub.Depth) - 1);
  const size_t offs = size_t(slice) * info.bytes;
  if(offs + info.bytes > sub.Data.size())
    return "The depth stencil read back was smaller than expected";

  uint32_t v = 0;
  if(info.bytes == 2)
  {
    uint16_t v16;
    memcpy(&v16, sub.Data.data() + offs, sizeof(v16));
    v = v16;
  }
  else
  {
    memcpy(&v, sub.Data.data() + offs, sizeof(v));
  }

  uint32_t d = 0, s = 0;
  UnpackDepthStencil(desc.Format, v, d, s);
  // D32 is read to 24 bits, and unpacked as that
  depth = float(double(d) / double((uint64_t(1) << info.depthBits) - 1));
  stencil = info.stencilBits > 0 ? int32_t(s) : -1;
  if(raw)
    *raw = d;

  return rdcstr();
}

bool WrappedD3DDevice9::CanRewriteDepthStencilPixel(D3DFORMAT format)
{
  if(format == D3DFMT_D16_LOCKABLE || format == D3DFMT_D32_LOCKABLE || format == D3DFMT_D32F_LOCKABLE)
    return true;
  // D32 is read to 24 bits, so writing that back would lose the rest
  DepthFormatInfo info;
  return format != D3DFMT_D32 && GetDepthFormatInfo(format, info);
}

rdcstr WrappedD3DDevice9::WriteDepthStencilPixel(IDirect3DSurface9 *ds, uint32_t x, uint32_t y,
                                                 uint32_t raw, uint32_t stencil)
{
  D3DSURFACE_DESC desc = {};
  ds->GetDesc(&desc);

  if(x >= desc.Width || y >= desc.Height)
    return "The pixel is outside the depth stencil";
  if(!CanRewriteDepthStencilPixel(desc.Format))
    return StringFormat::Fmt("%s pixels can't be written back exactly", ToStr(desc.Format).c_str());
  if(desc.MultiSampleType != D3DMULTISAMPLE_NONE)
    return "Pixels of multisampled depth stencils aren't written back";

  const RECT pixelRect = {LONG(x), LONG(y), LONG(x + 1), LONG(y + 1)};

  // the lockable formats are written directly, as they were read
  if(desc.Format == D3DFMT_D16_LOCKABLE || desc.Format == D3DFMT_D32_LOCKABLE ||
     desc.Format == D3DFMT_D32F_LOCKABLE)
  {
    D3DLOCKED_RECT locked = {};
    HRESULT hr = ds->LockRect(&locked, &pixelRect, 0);
    if(FAILED(hr))
      return StringFormat::Fmt("Couldn't lock the depth stencil: %s", ToStr(hr).c_str());
    if(desc.Format == D3DFMT_D16_LOCKABLE)
    {
      const uint16_t v = uint16_t(raw);
      memcpy(locked.pBits, &v, sizeof(v));
    }
    else
    {
      memcpy(locked.pBits, &raw, sizeof(raw));
    }
    ds->UnlockRect();
    return rdcstr();
  }

  if(m_Recording)
    return "Couldn't write the depth stencil, a state block was being recorded";

  DepthFormatInfo info;
  GetDepthFormatInfo(desc.Format, info);

  rdcstr err;
  if(!InitDepthWrite(err))
    return err;

  // drawn with the render target bound at the event, which the depth stencil goes with
  IDirect3DSurface9 *rt = Unwrap(m_RenderTargets[0]);
  if(rt == NULL)
    return "No render target is bound to draw the depth stencil's pixel with";

  D3D9DeviceState before;
  D3D9FetchDeviceState(m_device, m_InitParams.BehaviorFlags, m_LightIndices, m_PaletteNumbers,
                       before);

  const bool ownScene = SUCCEEDED(m_device->BeginScene());

  for(DWORD i = 1; i < D3D9_NUM_RENDER_TARGETS; i++)
    if(m_RenderTargets[i])
      m_device->SetRenderTarget(i, NULL);
  // the depth stencil may be a texture bound for sampling
  for(uint32_t slot = 0; slot < D3D9_NUM_TEXTURE_SLOTS; slot++)
    if(m_Bindings.textures[slot])
      m_device->SetTexture(D3D9SlotToSampler(slot), NULL);

  m_device->SetRenderTarget(0, rt);
  m_device->SetDepthStencilSurface(ds);
  const D3DVIEWPORT9 viewport = {0, 0, desc.Width, desc.Height, 0.0f, 1.0f};
  m_device->SetViewport(&viewport);
  m_device->SetScissorRect(&pixelRect);

  m_device->SetVertexShader(m_DepthReadback.vs);
  m_device->SetVertexDeclaration(m_DepthReadback.decl);
  m_device->SetStreamSourceFreq(0, 1);
  m_device->SetPixelShader(m_DepthReadback.depthConst);

  m_device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
  m_device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
  m_device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
  m_device->SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS);
  m_device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
  m_device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
  m_device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
  m_device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
  m_device->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
  m_device->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
  m_device->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
  m_device->SetRenderState(D3DRS_DEPTHBIAS, 0);
  m_device->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, 0);
  m_device->SetRenderState(D3DRS_FOGENABLE, FALSE);
  m_device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
  m_device->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, FALSE);
  m_device->SetRenderState(D3DRS_STENCILENABLE, info.stencilBits > 0 ? TRUE : FALSE);
  m_device->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
  m_device->SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_REPLACE);
  m_device->SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_REPLACE);
  m_device->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
  m_device->SetRenderState(D3DRS_STENCILREF, stencil);
  m_device->SetRenderState(D3DRS_STENCILWRITEMASK, 0xFF);
  m_device->SetRenderState(D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF);
  // NVIDIA's alpha to coverage switch
  m_device->SetRenderState(D3DRS_ADAPTIVETESS_Y, D3DFMT_UNKNOWN);

  const float halfPixel[4] = {-1.0f / float(desc.Width), 1.0f / float(desc.Height), 0.0f, 0.0f};
  m_device->SetVertexShaderConstantF(0, halfPixel, 1);
  const float params[4] = {float(raw), 0.0f, 0.0f, 0.0f};
  float formula[4];
  DepthFormula(info.depthBits, true, formula);
  m_device->SetPixelShaderConstantF(0, params, 1);
  m_device->SetPixelShaderConstantF(1, formula, 1);

  HRESULT hr =
      m_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, FullscreenQuad, sizeof(FullscreenVertex));
  if(FAILED(hr))
    err = StringFormat::Fmt("Couldn't write the depth stencil's pixel: %s", ToStr(hr).c_str());

  if(ownScene)
    m_device->EndScene();

  // put everything back, the targets first since setting render target 0 resets the viewport
  for(DWORD i = 0; i < D3D9_NUM_RENDER_TARGETS; i++)
    if(m_RenderTargets[i] || i == 0)
      m_device->SetRenderTarget(i, Unwrap(m_RenderTargets[i]));
  m_device->SetDepthStencilSurface(Unwrap(m_DepthStencil));

  D3D9DeviceState after;
  D3D9FetchDeviceState(m_device, m_InitParams.BehaviorFlags, m_LightIndices, m_PaletteNumbers, after);
  D3D9RestoreDeviceState(m_device, before, after);
  RestoreRealBindings(before.FVF);

  return err;
}
