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

// A temporary probe for pixel history's formats and targets (step 6.6): what the GPU does natively
// with what 6.6 relies on. Built into demos_x64.exe for the run and taken out again. Writes
// probe66.txt to PROBE_OUT. Sections:
//   A  each render target format: blending, 4x multisampling, system memory surfaces and textures
//   B  A8, L8 and L16 read through a system memory texture, and sampled
//   C  a multisampled pixel kept and put back with 1x1 StretchRects, sample by sample
//   D  where a multisampled draw's pixel shader runs, fully and partly covered
//   E  depth stencil formats: D16, D24S8, D24X8 surfaces with a colour target

#define _CRT_SECURE_NO_WARNINGS
#include <math.h>
#include <functional>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "d3d9_test.h"

typedef HRESULT(WINAPI *pD3DAssemble)(LPCVOID pSrcData, SIZE_T SrcDataSize, LPCSTR pSourceName,
                                      const D3D_SHADER_MACRO *pDefines, ID3DInclude *pInclude,
                                      UINT Flags, ID3DBlob **ppShader, ID3DBlob **ppErrorMsgs);

RD_TEST(D3D9_Pixel_History_Probe66, D3D9GraphicsTest)
{
  static constexpr const char *Description = "Probe of what pixel history 6.6 relies on";

  struct Vert
  {
    float x, y, z, rhw;
    DWORD c;
    float t[4];
  };
  static const DWORD VertFVF = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1 | D3DFVF_TEXCOORDSIZE4(0);

  FILE *out = NULL;
  pD3DAssemble assemble = NULL;
  uint32_t rng = 777;

  IDirect3DQuery9Ptr query;
  IDirect3DPixelShader9Ptr psT0, psTex, psC0;

  struct Fmt
  {
    D3DFORMAT f;
    const char *name;
    UINT bpp;
  };

  void P(const char *fmt, ...)
  {
    va_list args;
    va_start(args, fmt);
    vfprintf(out, fmt, args);
    va_end(args);
    fflush(out);
  }

  uint32_t Rand()
  {
    rng = rng * 1664525u + 1013904223u;
    return rng;
  }

  static DWORD Bits(float f)
  {
    DWORD b;
    memcpy(&b, &f, sizeof(b));
    return b;
  }

  IDirect3DPixelShader9Ptr PS(const char *src)
  {
    ID3DBlobPtr code, errors;
    IDirect3DPixelShader9Ptr ps;
    if(FAILED(assemble(src, strlen(src), NULL, NULL, NULL, 0, &code, &errors)) || !code)
    {
      P("# assemble failed: %s\n", errors ? (const char *)errors->GetBufferPointer() : "?");
      return ps;
    }
    if(FAILED(dev->CreatePixelShader((const DWORD *)code->GetBufferPointer(), &ps)))
      P("# CreatePixelShader failed for %s\n", src);
    return ps;
  }

  void BaseState()
  {
    dev->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS);
    dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_LIGHTING, FALSE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    dev->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_MULTISAMPLEANTIALIAS, TRUE);
    dev->SetRenderState(D3DRS_MULTISAMPLEMASK, 0xFFFFFFFF);
    dev->SetVertexShader(NULL);
    dev->SetFVF(VertFVF);
    dev->SetPixelShader(psT0);
    for(DWORD i = 1; i < 4; i++)
      dev->SetRenderTarget(i, NULL);
  }

  void SetViewport(IDirect3DSurface9 * rt)
  {
    D3DSURFACE_DESC d;
    rt->GetDesc(&d);
    D3DVIEWPORT9 vp = {0, 0, d.Width, d.Height, 0.0f, 1.0f};
    dev->SetViewport(&vp);
  }

  DWORD Query(const std::function<void()> &draw)
  {
    query->Issue(D3DISSUE_BEGIN);
    draw();
    query->Issue(D3DISSUE_END);
    DWORD n = 0;
    while(query->GetData(&n, sizeof(n), D3DGETDATA_FLUSH) == S_FALSE)
    {
    }
    return n;
  }

  // a whole A32B32G32R32F target read back, resolved if it's multisampled
  std::vector<float> ReadF(IDirect3DSurface9 * rt)
  {
    D3DSURFACE_DESC d;
    rt->GetDesc(&d);
    std::vector<float> ret(d.Width * d.Height * 4, -12345.0f);
    IDirect3DSurface9Ptr src = rt, resolve, sys;
    dev->EndScene();
    if(d.MultiSampleType != D3DMULTISAMPLE_NONE)
    {
      dev->CreateRenderTarget(d.Width, d.Height, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &resolve,
                              NULL);
      dev->StretchRect(rt, NULL, resolve, NULL, D3DTEXF_NONE);
      src = resolve;
    }
    dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, NULL);
    D3DLOCKED_RECT lr = {};
    if(SUCCEEDED(dev->GetRenderTargetData(src, sys)) &&
       SUCCEEDED(sys->LockRect(&lr, NULL, D3DLOCK_READONLY)))
    {
      for(UINT y = 0; y < d.Height; y++)
        memcpy(&ret[y * d.Width * 4], (const byte *)lr.pBits + y * lr.Pitch, d.Width * 16);
      sys->UnlockRect();
    }
    dev->BeginScene();
    return ret;
  }

  // the first 4 bytes of a target's pixel, resolved
  uint32_t ReadPixel8(IDirect3DSurface9 * rt, UINT x, UINT y)
  {
    UINT bpp = 4;
    D3DSURFACE_DESC d;
    rt->GetDesc(&d);
    IDirect3DSurface9Ptr resolve, sys;
    dev->CreateRenderTarget(d.Width, d.Height, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &resolve,
                            NULL);
    dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, NULL);
    if(d.Format == D3DFMT_A16B16G16R16F)
      bpp = 8;
    else if(d.Format == D3DFMT_A32B32G32R32F)
      bpp = 16;
    dev->EndScene();
    dev->StretchRect(rt, NULL, resolve, NULL, D3DTEXF_NONE);
    uint32_t ret = 0xdeadbeef;
    D3DLOCKED_RECT lr = {};
    if(SUCCEEDED(dev->GetRenderTargetData(resolve, sys)) &&
       SUCCEEDED(sys->LockRect(&lr, NULL, D3DLOCK_READONLY)))
    {
      memcpy(&ret, (const byte *)lr.pBits + y * lr.Pitch + x * bpp, 4);
      sys->UnlockRect();
    }
    dev->BeginScene();
    return ret;
  }

  static void Quad(Vert v[4], float l, float t, float r, float b, DWORD c, const float tc[4])
  {
    const float p[4][2] = {{l, t}, {r, t}, {l, b}, {r, b}};
    for(int i = 0; i < 4; i++)
      v[i] = {p[i][0], p[i][1], 0.5f, 1.0f, c, {tc[0], tc[1], tc[2], tc[3]}};
  }

  /////////////////////////////////////////////////////////////////////////////////////////////
  const Fmt fmts[17] = {
      {D3DFMT_A8R8G8B8, "A8R8G8B8", 4},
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

  void SectionA()
  {
    P("\n== A: render target formats ==\n");
    P("  format         rt-surface rt-texture blending 4x-ms(surface) sysmem-surface "
      "sysmem-texture\n");
    for(const Fmt &f : fmts)
    {
      auto ok = [](HRESULT hr) { return SUCCEEDED(hr) ? "yes" : "no"; };
      const HRESULT surf = d3d->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
                                                  D3DFMT_X8R8G8B8, D3DUSAGE_RENDERTARGET,
                                                  D3DRTYPE_SURFACE, f.f);
      const HRESULT tex = d3d->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
                                                 D3DFMT_X8R8G8B8, D3DUSAGE_RENDERTARGET,
                                                 D3DRTYPE_TEXTURE, f.f);
      const HRESULT blend = d3d->CheckDeviceFormat(
          D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8,
          D3DUSAGE_RENDERTARGET | D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING, D3DRTYPE_TEXTURE, f.f);
      DWORD levels = 0;
      const HRESULT ms = d3d->CheckDeviceMultiSampleType(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, f.f,
                                                         TRUE, D3DMULTISAMPLE_4_SAMPLES, &levels);
      IDirect3DSurface9Ptr sysSurf;
      IDirect3DTexture9Ptr sysTex;
      const HRESULT hs = dev->CreateOffscreenPlainSurface(4, 4, f.f, D3DPOOL_SYSTEMMEM, &sysSurf, NULL);
      const HRESULT ht = dev->CreateTexture(4, 4, 1, 0, f.f, D3DPOOL_SYSTEMMEM, &sysTex, NULL);
      // creating the multisampled target, which CheckDeviceMultiSampleType may promise wrongly
      IDirect3DSurface9Ptr msrt;
      const HRESULT hm = SUCCEEDED(ms) ? dev->CreateRenderTarget(4, 4, f.f, D3DMULTISAMPLE_4_SAMPLES,
                                                                 0, FALSE, &msrt, NULL)
                                       : ms;
      P("  %-14s %-10s %-10s %-8s %-14s %-14s %s\n", f.name, ok(surf), ok(tex), ok(blend), ok(hm),
        ok(hs), ok(ht));
    }
  }

  /////////////////////////////////////////////////////////////////////////////////////////////
  // A8, L8 and L16, which have no system memory surfaces: through system memory textures
  void SectionB()
  {
    P("\n== B: A8, L8, L16 through system memory textures, and sampled ==\n");
    const UINT W = 16, H = 16;
    for(const Fmt &f : {fmts[14], fmts[15], fmts[16]})
    {
      IDirect3DTexture9Ptr src, rt, back, one, oneBack;
      HRESULT hr = dev->CreateTexture(W, H, 1, 0, f.f, D3DPOOL_SYSTEMMEM, &src, NULL);
      if(SUCCEEDED(hr))
        hr = dev->CreateTexture(W, H, 1, D3DUSAGE_RENDERTARGET, f.f, D3DPOOL_DEFAULT, &rt, NULL);
      if(SUCCEEDED(hr))
        hr = dev->CreateTexture(W, H, 1, 0, f.f, D3DPOOL_SYSTEMMEM, &back, NULL);
      if(SUCCEEDED(hr))
        hr = dev->CreateTexture(1, 1, 1, D3DUSAGE_RENDERTARGET, f.f, D3DPOOL_DEFAULT, &one, NULL);
      if(SUCCEEDED(hr))
        hr = dev->CreateTexture(1, 1, 1, 0, f.f, D3DPOOL_SYSTEMMEM, &oneBack, NULL);
      if(FAILED(hr))
      {
        P("  %-6s couldn't create the textures: %08x\n", f.name, (UINT)hr);
        continue;
      }

      // every 8-bit value, random 16-bit ones
      std::vector<uint16_t> vals(W * H);
      for(UINT i = 0; i < W * H; i++)
        vals[i] = f.bpp == 1 ? uint16_t(i) : uint16_t(i < 4 ? (i == 0 ? 0 : i == 1 ? 65535 : i)
                                                            : Rand() >> 16);
      D3DLOCKED_RECT lr = {};
      src->LockRect(0, &lr, NULL, 0);
      for(UINT y = 0; y < H; y++)
        for(UINT x = 0; x < W; x++)
        {
          byte *p = (byte *)lr.pBits + y * lr.Pitch + x * f.bpp;
          if(f.bpp == 1)
            *p = byte(vals[y * W + x]);
          else
            memcpy(p, &vals[y * W + x], 2);
        }
      src->UnlockRect(0);

      dev->EndScene();
      const HRESULT up = dev->UpdateTexture(src, rt);
      IDirect3DSurface9Ptr rtSurf, backSurf, oneSurf, oneBackSurf;
      rt->GetSurfaceLevel(0, &rtSurf);
      back->GetSurfaceLevel(0, &backSurf);
      one->GetSurfaceLevel(0, &oneSurf);
      oneBack->GetSurfaceLevel(0, &oneBackSurf);
      const HRESULT get = dev->GetRenderTargetData(rtSurf, backSurf);
      int diff = 0;
      if(SUCCEEDED(get))
      {
        back->LockRect(0, &lr, NULL, D3DLOCK_READONLY);
        for(UINT y = 0; y < H; y++)
          for(UINT x = 0; x < W; x++)
          {
            uint16_t v = 0;
            memcpy(&v, (const byte *)lr.pBits + y * lr.Pitch + x * f.bpp, f.bpp);
            if(v != vals[y * W + x])
              diff++;
          }
        back->UnlockRect(0);
      }
      // a pixel alone: a 1x1 StretchRect into a 1x1 render target texture, read the same way
      int oneDiff = 0;
      HRESULT stretch = S_OK, getOne = S_OK;
      for(UINT i = 0; i < 16; i++)
      {
        const UINT x = (i * 5) % W, y = (i * 7) % H;
        const RECT r = {LONG(x), LONG(y), LONG(x + 1), LONG(y + 1)};
        stretch = dev->StretchRect(rtSurf, &r, oneSurf, NULL, D3DTEXF_NONE);
        getOne = dev->GetRenderTargetData(oneSurf, oneBackSurf);
        if(FAILED(stretch) || FAILED(getOne))
          break;
        oneBack->LockRect(0, &lr, NULL, D3DLOCK_READONLY);
        uint16_t v = 0;
        memcpy(&v, lr.pBits, f.bpp);
        oneBack->UnlockRect(0);
        if(v != vals[y * W + x])
          oneDiff++;
      }
      dev->BeginScene();

      // sampled with point filtering into a float target: c / max exactly?
      IDirect3DSurface9Ptr frt;
      dev->CreateRenderTarget(W, H, D3DFMT_A32B32G32R32F, D3DMULTISAMPLE_NONE, 0, FALSE, &frt, NULL);
      dev->SetRenderTarget(0, frt);
      dev->SetDepthStencilSurface(NULL);
      SetViewport(frt);
      BaseState();
      dev->SetPixelShader(psTex);
      dev->SetTexture(0, rt);
      dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
      dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
      dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
      Vert q[4];
      const float tc[4] = {0, 0, 0, 1};
      Quad(q, -0.5f, -0.5f, W - 0.5f, H - 0.5f, 0, tc);
      q[1].t[0] = q[3].t[0] = 1.0f;
      q[2].t[1] = q[3].t[1] = 1.0f;
      dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(Vert));
      dev->SetTexture(0, NULL);
      std::vector<float> s = ReadF(frt);
      int sampleDiff = 0;
      const double maxv = f.bpp == 1 ? 255.0 : 65535.0;
      float first[4] = {s[4], s[5], s[6], s[7]};
      for(UINT i = 0; i < W * H; i++)
      {
        const float want = float(double(vals[i]) / maxv);
        const float got = f.f == D3DFMT_A8 ? s[i * 4 + 3] : s[i * 4];
        if(Bits(got) != Bits(want))
        {
          if(sampleDiff < 3)
            P("    sampled %u: %.9g, %u / %.0f is %.9g\n", vals[i], got, vals[i], maxv, want);
          sampleDiff++;
        }
      }
      P("  %-6s UpdateTexture %08x; GetRenderTargetData into a system memory texture %08x, %d of %u "
        "differ; 1x1 StretchRect %08x then GetRenderTargetData %08x, %d of 16 differ; sampled, "
        "%d of %u differ from v / %.0f (value 1 samples as %g %g %g %g)\n",
        f.name, (UINT)up, (UINT)get, diff, W * H, (UINT)stretch, (UINT)getOne, oneDiff, sampleDiff,
        W * H, maxv, first[0], first[1], first[2], first[3]);
    }
  }

  /////////////////////////////////////////////////////////////////////////////////////////////
  // A multisampled pixel kept with a 1x1 StretchRect into a 1x1 multisampled target and put back
  void SectionC()
  {
    P("\n== C: a multisampled pixel kept and put back ==\n");
    const UINT W = 16, H = 16, X = 5, Y = 7;
    for(D3DFORMAT f : {D3DFMT_A8R8G8B8, D3DFMT_A16B16G16R16F, D3DFMT_A32B32G32R32F})
    {
      const char *name = f == D3DFMT_A8R8G8B8 ? "A8R8G8B8" : f == D3DFMT_A16B16G16R16F
                                                                 ? "A16B16G16R16F"
                                                                 : "A32B32G32R32F";
      IDirect3DSurface9Ptr rt, keep, keep16, whole, other;
      HRESULT hr = dev->CreateRenderTarget(W, H, f, D3DMULTISAMPLE_4_SAMPLES, 0, FALSE, &rt, NULL);
      if(FAILED(hr))
      {
        P("  %s: no 4x target (%08x)\n", name, (UINT)hr);
        continue;
      }
      const HRESULT hk =
          dev->CreateRenderTarget(1, 1, f, D3DMULTISAMPLE_4_SAMPLES, 0, FALSE, &keep, NULL);
      dev->CreateRenderTarget(W, H, f, D3DMULTISAMPLE_4_SAMPLES, 0, FALSE, &keep16, NULL);
      dev->CreateRenderTarget(W, H, f, D3DMULTISAMPLE_4_SAMPLES, 0, FALSE, &whole, NULL);
      dev->CreateRenderTarget(W, H, f, D3DMULTISAMPLE_4_SAMPLES, 0, FALSE, &other, NULL);

      // the pixel's samples made different: black, then a white triangle whose edge crosses it
      auto paint = [&](IDirect3DSurface9 *s) {
        dev->SetRenderTarget(0, s);
        dev->SetDepthStencilSurface(NULL);
        SetViewport(s);
        BaseState();
        dev->Clear(0, NULL, D3DCLEAR_TARGET, 0, 1.0f, 0);
        dev->SetPixelShader(psC0);
        const float white[4] = {1, 1, 1, 1};
        dev->SetPixelShaderConstantF(0, white, 1);
        const float tc[4] = {};
        Vert v[3] = {
            {-10.0f, -10.0f, 0.5f, 1.0f, 0, {}},
            {30.0f, -10.0f, 0.5f, 1.0f, 0, {}},
            {-10.0f, 30.0f, 0.5f, 1.0f, 0, {}},
        };
        (void)tc;
        // an edge x + y = 12.1 through (5, 7): samples either side of it
        v[1].x = 12.1f + 10.0f;
        v[2].y = 12.1f + 10.0f;
        dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, v, sizeof(Vert));
      };
      paint(rt);
      paint(whole);

      const RECT px = {LONG(X), LONG(Y), LONG(X + 1), LONG(Y + 1)};
      dev->EndScene();
      const HRESULT save1 = SUCCEEDED(hk) ? dev->StretchRect(rt, &px, keep, NULL, D3DTEXF_NONE) : hk;
      const HRESULT save16 = dev->StretchRect(rt, &px, keep16, &px, D3DTEXF_NONE);
      dev->BeginScene();
      const uint32_t before = ReadPixel8(rt, X, Y);

      // overwritten
      dev->SetRenderTarget(0, rt);
      SetViewport(rt);
      dev->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 50, 100, 150), 1.0f, 0);

      // put back from the 1x1 one, else from the full size one
      dev->EndScene();
      const HRESULT restore1 =
          SUCCEEDED(save1) ? dev->StretchRect(keep, NULL, rt, &px, D3DTEXF_NONE) : save1;
      HRESULT restore16 = E_FAIL;
      if(FAILED(restore1))
        restore16 = dev->StretchRect(keep16, &px, rt, &px, D3DTEXF_NONE);
      dev->BeginScene();
      const uint32_t after = ReadPixel8(rt, X, Y);

      // sample by sample: squaring each sample (blend DESTCOLOR, ZERO with the shader output 1
      // gives dest * 1... so instead src * dest with the source the dest itself: draw white with
      // SRCBLEND DESTCOLOR, DESTBLEND ZERO times a constant 0.5 colour) halves; to tell samples
      // apart a non-linear op is needed: MIN with 0.25
      auto minQuarter = [&](IDirect3DSurface9 *s) {
        dev->SetRenderTarget(0, s);
        SetViewport(s);
        BaseState();
        dev->SetPixelShader(psC0);
        const float q4[4] = {0.25f, 0.25f, 0.25f, 0.25f};
        dev->SetPixelShaderConstantF(0, q4, 1);
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_MIN);
        dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
        dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
        Vert q[4];
        const float tc[4] = {};
        Quad(q, -1.0f, -1.0f, W + 1.0f, H + 1.0f, 0, tc);
        dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(Vert));
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
      };
      minQuarter(rt);
      minQuarter(whole);
      const uint32_t gotMin = ReadPixel8(rt, X, Y), wantMin = ReadPixel8(whole, X, Y);
      P("  %s: keep 1x1 %08x (create %08x), keep same size %08x; resolved %08x, overwritten then "
        "put back (1x1 %08x, same size %08x) %08x; each sample MIN 0.25 resolved %08x, the untouched "
        "copy's %08x: %s\n",
        name, (UINT)save1, (UINT)hk, (UINT)save16, before, (UINT)restore1, (UINT)restore16, after,
        gotMin, wantMin, gotMin == wantMin ? "same samples" : "DIFFERENT samples");
    }
  }

  /////////////////////////////////////////////////////////////////////////////////////////////
  // where a 4x float target's pixel shader runs: texcoords are the screen position
  void SectionD()
  {
    P("\n== D: where a multisampled draw's pixel shader runs ==\n");
    const UINT W = 16, H = 16, X = 5, Y = 7;
    IDirect3DSurface9Ptr ms, single;
    HRESULT hr = dev->CreateRenderTarget(W, H, D3DFMT_A32B32G32R32F, D3DMULTISAMPLE_4_SAMPLES, 0,
                                         FALSE, &ms, NULL);
    dev->CreateRenderTarget(W, H, D3DFMT_A32B32G32R32F, D3DMULTISAMPLE_NONE, 0, FALSE, &single, NULL);
    if(FAILED(hr))
    {
      P("  no 4x A32B32G32R32F target: %08x\n", (UINT)hr);
      return;
    }
    // texcoords = screen position, so the output says where it ran. Triangles over (5, 7), with
    // the top left corner at (cx, cy) and the edges going right and down
    struct Case
    {
      const char *what;
      float cx, cy;
      DWORD mask;
      BOOL msaa;
    } cases[] = {
        {"fully covered", -10.0f, -10.0f, 0xF, TRUE},
        {"left edge at x 5.1: the centre not covered", 5.1f, -10.0f, 0xF, TRUE},
        {"left edge at x 4.9: the centre covered", 4.9f, -10.0f, 0xF, TRUE},
        {"top edge at y 7.2: the centre not covered", -10.0f, 7.2f, 0xF, TRUE},
        {"fully covered, MULTISAMPLEMASK 0x1", -10.0f, -10.0f, 0x1, TRUE},
        {"fully covered, MULTISAMPLEMASK 0x8", -10.0f, -10.0f, 0x8, TRUE},
        {"fully covered, MULTISAMPLEANTIALIAS FALSE", -10.0f, -10.0f, 0xF, FALSE},
        {"left edge at x 5.1, MULTISAMPLEANTIALIAS FALSE", 5.1f, -10.0f, 0xF, FALSE},
    };
    for(const Case &c : cases)
    {
      for(int target = 0; target < 2; target++)
      {
        IDirect3DSurface9 *rt = target == 0 ? ms.GetInterfacePtr() : single.GetInterfacePtr();
        dev->SetRenderTarget(0, rt);
        dev->SetDepthStencilSurface(NULL);
        SetViewport(rt);
        BaseState();
        dev->Clear(0, NULL, D3DCLEAR_TARGET, 0, 1.0f, 0);
        dev->SetRenderState(D3DRS_MULTISAMPLEMASK, c.mask);
        dev->SetRenderState(D3DRS_MULTISAMPLEANTIALIAS, c.msaa);
        const float big = 200.0f;
        Vert v[3] = {
            {c.cx, c.cy, 0.5f, 1.0f, 0, {c.cx, c.cy, 0.0f, 1.0f}},
            {c.cx + big, c.cy, 0.5f, 1.0f, 0, {c.cx + big, c.cy, 0.0f, 1.0f}},
            {c.cx, c.cy + big, 0.5f, 1.0f, 0, {c.cx, c.cy + big, 0.0f, 1.0f}},
        };
        const RECT r = {LONG(X), LONG(Y), LONG(X + 1), LONG(Y + 1)};
        dev->SetScissorRect(&r);
        dev->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
        const DWORD n =
            Query([&]() { dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, v, sizeof(Vert)); });
        std::vector<float> f = ReadF(rt);
        const float *p = &f[(Y * W + X) * 4];
        // the resolve is the covered samples' outputs averaged with 0s: times 4 / samples
        const float scale = target == 0 && n > 0 && c.msaa ? 4.0f / float(n) : 1.0f;
        P("  %-48s %s: %u samples, output (%.6f, %.6f) scaled from the resolve (%.6f, %.6f, %g)\n",
          c.what, target == 0 ? "4x" : "1x", n, p[0] * scale, p[1] * scale, p[0], p[1], p[3]);
      }
    }
  }

  /////////////////////////////////////////////////////////////////////////////////////////////
  void SectionE()
  {
    P("\n== E: depth stencil formats ==\n");
    const D3DFORMAT INTZ = (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z');
    struct DF
    {
      D3DFORMAT f;
      const char *name;
    } dfs[] = {{D3DFMT_D16, "D16"},
               {D3DFMT_D24S8, "D24S8"},
               {D3DFMT_D24X8, "D24X8"},
               {INTZ, "INTZ"},
               {D3DFMT_D16_LOCKABLE, "D16_LOCKABLE"},
               {D3DFMT_D32F_LOCKABLE, "D32F_LOCKABLE"}};
    for(const DF &d : dfs)
    {
      const HRESULT s = d3d->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8,
                                               D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_SURFACE, d.f);
      const HRESULT t = d3d->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8,
                                               D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE, d.f);
      const HRESULT m = d3d->CheckDeviceMultiSampleType(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, d.f,
                                                        TRUE, D3DMULTISAMPLE_4_SAMPLES, NULL);
      P("  %-14s surface %s, texture %s, 4x %s\n", d.name, SUCCEEDED(s) ? "yes" : "no",
        SUCCEEDED(t) ? "yes" : "no", SUCCEEDED(m) ? "yes" : "no");
    }
  }

  int main()
  {
    if(!Init())
      return 3;
    HMODULE d3dcompiler = LoadLibraryA("d3dcompiler_47.dll");
    assemble = d3dcompiler ? (pD3DAssemble)GetProcAddress(d3dcompiler, "D3DAssemble") : NULL;
    if(!assemble)
      return 4;

    const char *dir = getenv("PROBE_OUT");
    out = fopen((std::string(dir ? dir : ".") + "/probe66.txt").c_str(), "w");
    if(!out)
      return 5;

    D3DADAPTER_IDENTIFIER9 ident = {};
    d3d->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &ident);
    P("adapter %s, driver %u.%u.%u.%u\n", ident.Description, HIWORD(ident.DriverVersion.HighPart),
      LOWORD(ident.DriverVersion.HighPart), HIWORD(ident.DriverVersion.LowPart),
      LOWORD(ident.DriverVersion.LowPart));

    psT0 = PS("ps_2_0\ndcl t0\nmov oC0, t0\n");
    psTex = PS("ps_2_0\ndcl t0.xy\ndcl_2d s0\ntexld r0, t0, s0\nmov oC0, r0\n");
    psC0 = PS("ps_2_0\nmov oC0, c0\n");
    dev->CreateQuery(D3DQUERYTYPE_OCCLUSION, &query);
    if(!psT0 || !psTex || !psC0 || !query)
      return 6;

    dev->BeginScene();
    SectionA();
    SectionB();
    SectionC();
    SectionD();
    SectionE();
    dev->EndScene();

    fclose(out);
    out = NULL;
    TEST_LOG("done");
    return 0;
  }
};

REGISTER_TEST();
