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

#include "d3d9_device.h"
#include "d3d9_replay.h"
#include "d3d9_resources.h"

// Pixel history
// -------------
// The replay controller passes the events up to the current one that wrote the target (GetUsage):
// draws with it bound as a render target or depth stencil, Clear and ColorFill, the copies
// (StretchRect, UpdateSurface, UpdateTexture) and GenerateMipSubLevels. The frame is replayed up to
// each event in turn, the same partial replays the counters use (d3d9_counters.cpp), and an event
// that wrote the pixel gets a modification with the pixel before and after it. What the GPU does
// that this relies on was measured natively first (test_reports/d3d9_step6_1_native_probe.md).
//
// * Which draws touched the pixel: the draw is replayed inside an occlusion query, with the
//   constant colour shader of the vertex shader's model (as the overlays draw, d3d9_overlay.cpp)
//   and a scissor rect of the one pixel, and with culling, the depth and stencil tests, the alpha
//   test, user clip planes and colour writes off, as D3D11 does. So everything the draw rasterises
//   at the pixel counts, whether or not it then passed its tests. Depth clipping can't be turned
//   off, so a draw whose fragments at the pixel are all outside the depth range isn't listed.
// * Why a listed draw's fragments failed: the query is repeated with the pipeline's stages turned
//   back on in order (culling, user clip planes, the sample mask, the pixel shader with the alpha
//   test, the depth test, the stencil test), and the first that leaves nothing is the reason, as
//   D3D11's tests are. The scissor test is decided on the CPU. D3D9's user clip planes are
//   reported as viewClipped, since no other flag is closer.
// * The fragments within a draw: one per primitive that reaches the pixel shader there (culling
//   and clip planes on), in the order the GPU draws them. Fragment k's primitive p is found by
//   bisecting the draw's primitives: drawing only the first n of them (instance by instance, with
//   instancing) and counting what reaches the pixel. Parts of a draw drawn from its start draw
//   what the whole draw does, bit for bit (6.1). Then for each fragment:
//   - the target after it: the pixel is put back as it was before the draw, exactly (a 1x1
//     StretchRect for colour, WriteDepthStencilPixel for depth and stencil), and the primitives up
//     to p are drawn with the draw's own state, scissored to the pixel. Blending, the depth test
//     and the stencil test all see the fragments before it. Its preMod is the one before's postMod.
//   - whether it passed: the occlusion query around that draw counts one more than the one for
//     the fragment before.
//   - whether the shader discarded it (texkill, the alpha test, alpha to coverage): the count with
//     the shader and no depth or stencil test grows by one or not.
//   - its shader output: the primitives up to p drawn into a float target at the target's index,
//     with blending off, colour writes on and the depth test ALWAYS writing depth, so it's what
//     the fragment output and its depth as the depth stencil stores it.
//   - a fragment that wasn't discarded and didn't pass failed the depth test if its depth doesn't
//     pass the draw's ZFUNC against the stored depth before it, and otherwise the stencil test.
//   Up to 255 fragments are listed, as on the other APIs: past that the last one stands for the
//   rest. A draw with one fragment keeps the draw's own failure and values. Multisampled targets,
//   depth stencils that can't be written back exactly and patches aren't split yet.
// * Clears and copies are decided on the CPU: Clear writes inside the viewport, the scissor rect
//   when the scissor test is on, and its rects; ColorFill, StretchRect and UpdateSurface only in
//   their destination rectangle (D3D9WriteRegion, kept at load). UpdateTexture and
//   GenerateMipSubLevels are listed for any pixel of the subresources they write.
// * Values: a colour target's pixel is copied into a 1x1 render target of its format with
//   StretchRect, which resolves multisampled targets, and read back. A depth stencil's pixel is
//   read with the depth and stencil tests (ReadDepthStencilPixel, d3d9_depth.cpp). A colour
//   target's modifications have the bound depth stencil's values too, for draws.
// * As on D3D11, clears are modifications of their own, the copies and GenerateMipSubLevels are
//   direct writes, and a colour clear has no depth and a depth clear no colour.

// d3d9_pixel.cpp and d3d9_overlay.cpp
bool D3D9DecodeTexel(D3DFORMAT format, const byte *p, FloatVector &out);
uint32_t D3D9BoundVertexShaderMajor(IDirect3DDevice9 *dev);

namespace
{
// as on the other APIs, which count fragments in 8 bits of stencil
const size_t MaxFragments = 255;

bool Contains(const RECT &r, uint32_t x, uint32_t y)
{
  return LONG(x) >= r.left && LONG(x) < r.right && LONG(y) >= r.top && LONG(y) < r.bottom;
}

// waits for a query's result. Returns false if it doesn't arrive, e.g. when the device is lost.
bool WaitForQuery(IDirect3DQuery9 *query, void *data, DWORD size)
{
  for(uint32_t i = 0; i < 1000000; i++)
  {
    HRESULT hr = query->GetData(data, size, D3DGETDATA_FLUSH);
    if(hr == S_OK)
      return true;
    if(hr != S_FALSE)
      return false;
    if(i > 1000)
      Threading::Sleep(0);
  }
  return false;
}

// a 1x1 render target of a format, or a 1x1 render target texture's level for formats that are
// only render targets as textures
HRESULT CreateOnePixel(IDirect3DDevice9 *dev, D3DFORMAT fmt, IDirect3DSurface9 **surf,
                       IDirect3DTexture9 **tex)
{
  HRESULT hr = dev->CreateRenderTarget(1, 1, fmt, D3DMULTISAMPLE_NONE, 0, FALSE, surf, NULL);
  if(FAILED(hr))
  {
    hr = dev->CreateTexture(1, 1, 1, D3DUSAGE_RENDERTARGET, fmt, D3DPOOL_DEFAULT, tex, NULL);
    if(SUCCEEDED(hr))
      hr = (*tex)->GetSurfaceLevel(0, surf);
  }
  return hr;
}

// Reads single pixels of render targets of one format, through a 1x1 render target and a 1x1
// system memory surface of that format. Also keeps one pixel to write back.
struct PixelReader
{
  IDirect3DSurface9 *one = NULL;
  IDirect3DTexture9 *oneTex = NULL;
  IDirect3DSurface9 *saved = NULL;
  IDirect3DTexture9 *savedTex = NULL;
  IDirect3DSurface9 *sysmem = NULL;
  D3DFORMAT format = D3DFMT_UNKNOWN;
  rdcstr error;

  bool Init(IDirect3DDevice9 *dev, D3DFORMAT fmt)
  {
    format = fmt;
    HRESULT hr = CreateOnePixel(dev, fmt, &one, &oneTex);
    if(SUCCEEDED(hr))
      hr = CreateOnePixel(dev, fmt, &saved, &savedTex);
    if(SUCCEEDED(hr))
      hr = dev->CreateOffscreenPlainSurface(1, 1, fmt, D3DPOOL_SYSTEMMEM, &sysmem, NULL);
    if(FAILED(hr))
    {
      error = StringFormat::Fmt("%s pixels can't be read back: %s", ToStr(fmt).c_str(),
                                ToStr(hr).c_str());
      Release();
      return false;
    }
    return true;
  }

  bool Read(IDirect3DDevice9 *dev, IDirect3DSurface9 *src, uint32_t x, uint32_t y, FloatVector &out)
  {
    if(!sysmem)
      return false;

    const RECT rect = {LONG(x), LONG(y), LONG(x + 1), LONG(y + 1)};
    HRESULT hr = dev->StretchRect(src, &rect, one, NULL, D3DTEXF_NONE);
    if(SUCCEEDED(hr))
      hr = dev->GetRenderTargetData(one, sysmem);
    D3DLOCKED_RECT locked = {};
    if(SUCCEEDED(hr))
      hr = sysmem->LockRect(&locked, NULL, D3DLOCK_READONLY);
    if(FAILED(hr))
    {
      error = StringFormat::Fmt("Couldn't read the pixel back: %s", ToStr(hr).c_str());
      return false;
    }

    const bool decoded = D3D9DecodeTexel(format, (const byte *)locked.pBits, out);
    sysmem->UnlockRect();
    if(!decoded)
      error = StringFormat::Fmt("%s pixels can't be decoded", ToStr(format).c_str());
    return decoded;
  }

  // keeps a copy of src's pixel, which Restore writes back exactly
  bool Save(IDirect3DDevice9 *dev, IDirect3DSurface9 *src, uint32_t x, uint32_t y)
  {
    const RECT rect = {LONG(x), LONG(y), LONG(x + 1), LONG(y + 1)};
    return saved && SUCCEEDED(dev->StretchRect(src, &rect, saved, NULL, D3DTEXF_NONE));
  }

  bool Restore(IDirect3DDevice9 *dev, IDirect3DSurface9 *dst, uint32_t x, uint32_t y)
  {
    const RECT rect = {LONG(x), LONG(y), LONG(x + 1), LONG(y + 1)};
    return saved && SUCCEEDED(dev->StretchRect(saved, NULL, dst, &rect, D3DTEXF_NONE));
  }

  void Release()
  {
    SAFE_RELEASE(one);
    SAFE_RELEASE(oneTex);
    SAFE_RELEASE(saved);
    SAFE_RELEASE(savedTex);
    SAFE_RELEASE(sysmem);
  }
};

// the real surface of a texture's subresource, or of a surface, with a reference added
IDirect3DSurface9 *SubresourceSurface(D3D9ResourceManager *rm, ResourceId id, const Subresource &sub)
{
  WrappedD3D9Object *obj = rm->HasResource(id) ? GetWrappedObject(rm->GetResource(id)) : NULL;
  if(obj == NULL)
    return NULL;

  IDirect3DSurface9 *surf = NULL;
  switch(obj->GetResourceType())
  {
    case Resource_Texture:
      ((WrappedD3DTexture9 *)obj)->GetReal()->GetSurfaceLevel(sub.mip, &surf);
      break;
    case Resource_CubeTexture:
      ((WrappedD3DCubeTexture9 *)obj)
          ->GetReal()
          ->GetCubeMapSurface((D3DCUBEMAP_FACES)RDCMIN(sub.slice, 5U), sub.mip, &surf);
      break;
    case Resource_Surface:
      surf = ((WrappedD3DSurface9 *)obj)->GetReal();
      surf->AddRef();
      break;
    default: break;
  }
  return surf;
}

// whether a fragment whose depth is stored as frag passes the depth test against stored, both as
// the depth stencil stores them (ReadDepthStencilPixel's raw values)
bool DepthTestPasses(DWORD func, uint32_t frag, uint32_t stored, bool isFloat)
{
  double f = frag, s = stored;
  if(isFloat)
  {
    float ff, sf;
    memcpy(&ff, &frag, sizeof(ff));
    memcpy(&sf, &stored, sizeof(sf));
    f = ff;
    s = sf;
  }
  switch(func)
  {
    case D3DCMP_NEVER: return false;
    case D3DCMP_LESS: return f < s;
    case D3DCMP_EQUAL: return f == s;
    case D3DCMP_LESSEQUAL: return f <= s;
    case D3DCMP_GREATER: return f > s;
    case D3DCMP_NOTEQUAL: return f != s;
    case D3DCMP_GREATEREQUAL: return f >= s;
    default: return true;
  }
}

// The stages of the pipeline turned back on in order, to see why a draw's fragments failed
enum Stage
{
  Stage_Rasterise,
  Stage_Cull,
  Stage_ClipPlanes,
  Stage_SampleMask,
  Stage_Shader,
  Stage_Depth,
  Stage_Stencil,
};

// the draw's own state that the tests turn off and on
struct TestedState
{
  DWORD cull = D3DCULL_NONE, clipPlanes = 0, scissorTest = FALSE, sampleMask = ~0U,
        alphaTest = FALSE, atoc = D3DFMT_UNKNOWN, zenable = D3DZB_FALSE, zfunc = D3DCMP_ALWAYS,
        stencil = FALSE, twoSided = FALSE;
  RECT scissor = {};
  IDirect3DPixelShader9 *ps = NULL;
  float psConst0[4] = {};

  void Read(IDirect3DDevice9 *dev)
  {
    dev->GetRenderState(D3DRS_CULLMODE, &cull);
    dev->GetRenderState(D3DRS_CLIPPLANEENABLE, &clipPlanes);
    dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissorTest);
    dev->GetRenderState(D3DRS_MULTISAMPLEMASK, &sampleMask);
    dev->GetRenderState(D3DRS_ALPHATESTENABLE, &alphaTest);
    dev->GetRenderState(D3DRS_ADAPTIVETESS_Y, &atoc);
    dev->GetRenderState(D3DRS_ZENABLE, &zenable);
    dev->GetRenderState(D3DRS_ZFUNC, &zfunc);
    dev->GetRenderState(D3DRS_STENCILENABLE, &stencil);
    dev->GetRenderState(D3DRS_TWOSIDEDSTENCILMODE, &twoSided);
    dev->GetScissorRect(&scissor);
    dev->GetPixelShader(&ps);
    dev->GetPixelShaderConstantF(0, psConst0, 1);
  }

  // whether the pixel shader stage can remove fragments: texkill, the alpha test, alpha to
  // coverage. Fixed function pixel processing has no texkill.
  bool CanDiscard() const { return ps || alphaTest || atoc != D3DFMT_UNKNOWN; }

  void Release() { SAFE_RELEASE(ps); }
};

// A draw's parameters, from its chunk, and its instancing, to draw the first primitives of it
struct DrawParams
{
  enum Kind
  {
    None,
    Draw,
    DrawIndexed,
    DrawUP,
    DrawIndexedUP,
  } kind = None;
  D3DPRIMITIVETYPE type = D3DPT_TRIANGLELIST;
  // per instance
  uint32_t primCount = 0;
  uint32_t startVertex = 0;
  int32_t baseVertex = 0;
  uint32_t minIndex = 0, numVertices = 0, startIndex = 0;
  const D3D9UserPrimitiveData *up = NULL;

  // instancing: the streams of indexed data, whose frequency is the instance count, and of
  // instance data, with their divisors
  uint32_t instances = 1;
  rdcarray<UINT> indexedStreams;
  struct InstanceStream
  {
    UINT stream = 0;
    IDirect3DVertexBuffer9 *vb = NULL;
    UINT offset = 0, stride = 0, divisor = 1;
  };
  rdcarray<InstanceStream> instanceStreams;

  // reads the draw at eventId, with the device at its state. False if it can't be drawn in part.
  bool Init(WrappedD3DDevice9 *wrapped, IDirect3DDevice9 *dev, uint32_t eventId)
  {
    Release();

    const ActionDescription *action = wrapped->GetAction(eventId);
    SDFile *file = wrapped->GetStructuredFile();
    if(action == NULL || action->events.empty() || file == NULL)
      return false;
    const uint32_t chunkIdx = action->events.back().chunkIndex;
    if(chunkIdx >= file->chunks.size() || file->chunks[chunkIdx] == NULL)
      return false;
    const SDChunk *chunk = file->chunks[chunkIdx];

    auto u32 = [chunk](const char *name, uint32_t &out) {
      const SDObject *o = chunk->FindChild(name);
      if(o)
        out = o->AsUInt32();
      return o != NULL;
    };

    uint32_t prim = 0;
    bool ok = u32("PrimitiveType", prim);
    type = (D3DPRIMITIVETYPE)prim;

    switch((D3D9Chunk)chunk->metadata.chunkID)
    {
      case D3D9Chunk::DrawPrimitive:
        kind = Draw;
        ok = ok && u32("StartVertex", startVertex) && u32("PrimitiveCount", primCount);
        break;
      case D3D9Chunk::DrawIndexedPrimitive:
      {
        kind = DrawIndexed;
        const SDObject *base = chunk->FindChild("BaseVertexIndex");
        ok = ok && base && u32("MinVertexIndex", minIndex) && u32("NumVertices", numVertices) &&
             u32("startIndex", startIndex) && u32("primCount", primCount);
        if(base)
          baseVertex = base->AsInt32();
        break;
      }
      case D3D9Chunk::DrawPrimitiveUP:
        kind = DrawUP;
        ok = ok && u32("PrimitiveCount", primCount);
        break;
      case D3D9Chunk::DrawIndexedPrimitiveUP:
        kind = DrawIndexedUP;
        ok = ok && u32("MinVertexIndex", minIndex) && u32("NumVertices", numVertices) &&
             u32("PrimitiveCount", primCount);
        break;
      // patches, ProcessVertices
      default: return false;
    }

    if(kind == DrawUP || kind == DrawIndexedUP)
    {
      up = wrapped->GetUserPrimitives(eventId);
      ok = ok && up && !up->vertices.empty() && (kind == DrawUP || !up->indices.empty());
    }

    // only indexed draws are instanced
    if(ok && kind == DrawIndexed)
    {
      for(UINT s = 0; s < D3D9_NUM_STREAMS; s++)
      {
        UINT freq = 1;
        if(FAILED(dev->GetStreamSourceFreq(s, &freq)))
          continue;
        if(freq & D3DSTREAMSOURCE_INDEXEDDATA)
        {
          instances = RDCMAX(1U, freq & 0x3FFFFFFF);
          indexedStreams.push_back(s);
        }
        else if(freq & D3DSTREAMSOURCE_INSTANCEDATA)
        {
          InstanceStream is;
          is.stream = s;
          is.divisor = RDCMAX(1U, freq & 0x3FFFFFFF);
          dev->GetStreamSource(s, &is.vb, &is.offset, &is.stride);
          instanceStreams.push_back(is);
        }
      }
    }

    return ok && primCount > 0;
  }

  uint32_t TotalPrimitives() const { return primCount * instances; }

  void DrawPart(IDirect3DDevice9 *dev, uint32_t count) const
  {
    switch(kind)
    {
      case Draw: dev->DrawPrimitive(type, startVertex, count); break;
      case DrawIndexed:
        dev->DrawIndexedPrimitive(type, baseVertex, minIndex, numVertices, startIndex, count);
        break;
      case DrawUP: dev->DrawPrimitiveUP(type, count, up->vertices.data(), up->stride); break;
      case DrawIndexedUP:
        dev->DrawIndexedPrimitiveUP(type, minIndex, numVertices, count, up->indices.data(),
                                    up->index32 ? D3DFMT_INDEX32 : D3DFMT_INDEX16,
                                    up->vertices.data(), up->stride);
        break;
      case None: break;
    }
  }

  // Draws the first prims primitives in the order the GPU draws them: D3D9 draws instance by
  // instance, so the whole instances before, then the start of the next one alone, with the
  // instance data moved on to it. Each part starts at the draw's first vertex, which keeps strips'
  // windings (6.1).
  void DrawPrefix(IDirect3DDevice9 *dev, uint32_t prims) const
  {
    if(prims == 0)
      return;

    if(instances <= 1)
    {
      DrawPart(dev, RDCMIN(prims, primCount));
      return;
    }

    const uint32_t whole = RDCMIN(prims / primCount, instances), rest = prims - whole * primCount;
    if(whole > 0)
    {
      for(UINT s : indexedStreams)
        dev->SetStreamSourceFreq(s, D3DSTREAMSOURCE_INDEXEDDATA | whole);
      DrawPart(dev, primCount);
    }
    if(rest > 0 && whole < instances)
    {
      for(UINT s : indexedStreams)
        dev->SetStreamSourceFreq(s, D3DSTREAMSOURCE_INDEXEDDATA | 1);
      for(const InstanceStream &is : instanceStreams)
        dev->SetStreamSource(is.stream, is.vb, is.offset + (whole / is.divisor) * is.stride,
                             is.stride);
      DrawPart(dev, rest);
      for(const InstanceStream &is : instanceStreams)
        dev->SetStreamSource(is.stream, is.vb, is.offset, is.stride);
    }
    for(UINT s : indexedStreams)
      dev->SetStreamSourceFreq(s, D3DSTREAMSOURCE_INDEXEDDATA | instances);
  }

  void Release()
  {
    for(InstanceStream &is : instanceStreams)
      SAFE_RELEASE(is.vb);
    instanceStreams.clear();
    indexedStreams.clear();
    instances = 1;
    kind = None;
    up = NULL;
  }
};

// a pixel's values, and its depth as the depth stencil stores it
struct PixelValues
{
  ModificationValue v;
  uint32_t rawDepth = 0;
};
};

rdcarray<PixelModification> D3D9Replay::PixelHistory(rdcarray<EventUsage> events, ResourceId target,
                                                     uint32_t x, uint32_t y, const Subresource &sub,
                                                     CompType typeCast)
{
  rdcarray<PixelModification> history;

  if(events.empty())
    return history;

  IDirect3DDevice9 *dev = m_pDevice->GetReal();

  IDirect3DSurface9 *targetSurf = SubresourceSurface(m_pDevice->GetResourceManager(), target, sub);
  if(targetSurf == NULL)
  {
    RDCERR("Pixel history: %s mip %u slice %u isn't a surface that can be drawn to",
           ToStr(target).c_str(), sub.mip, sub.slice);
    return history;
  }

  D3DSURFACE_DESC targetDesc = {};
  targetSurf->GetDesc(&targetDesc);
  const bool targetIsDepth = (targetDesc.Usage & D3DUSAGE_DEPTHSTENCIL) != 0;

  if(x >= targetDesc.Width || y >= targetDesc.Height)
  {
    SAFE_RELEASE(targetSurf);
    return history;
  }

  PixelReader reader;
  bool canReadColour = false;
  if(!targetIsDepth)
  {
    canReadColour = reader.Init(dev, targetDesc.Format);
    if(!canReadColour)
      RDCWARN("Pixel history: %s", reader.error.c_str());
  }

  // the queries that find which draws touched the pixel. Without them every draw is listed.
  IDirect3DQuery9 *occlusion = NULL;
  dev->CreateQuery(D3DQUERYTYPE_OCCLUSION, &occlusion);
  const bool canQuery = occlusion != NULL && InitOverlayRender();
  if(!canQuery)
    RDCWARN("Pixel history: occlusion queries aren't available, so every draw is listed");

  // the float target that shader outputs are drawn to, made when a draw is split into fragments
  IDirect3DSurface9 *shaderOutRT = NULL;
  PixelReader shaderOutReader;
  bool triedShaderOut = false;
  auto initShaderOut = [&]() {
    if(triedShaderOut)
      return shaderOutRT != NULL;
    triedShaderOut = true;
    for(D3DFORMAT fmt : {D3DFMT_A32B32G32R32F, D3DFMT_A16B16G16R16F})
    {
      if(SUCCEEDED(dev->CreateRenderTarget(targetDesc.Width, targetDesc.Height, fmt,
                                           D3DMULTISAMPLE_NONE, 0, FALSE, &shaderOutRT, NULL)) &&
         shaderOutReader.Init(dev, fmt))
        return true;
      SAFE_RELEASE(shaderOutRT);
    }
    RDCWARN("Pixel history: no float render target for shader outputs");
    return false;
  };

  const RECT pixel = {LONG(x), LONG(y), LONG(x + 1), LONG(y + 1)};

  // where the surface is bound, or -1
  auto targetIndex = [&]() {
    for(uint32_t i = 0; i < D3D9_NUM_RENDER_TARGETS; i++)
      if(Unwrap(m_pDevice->GetBoundRenderTarget(i)) == targetSurf)
        return int(i);
    return -1;
  };

  // whether the surface is bound where the event writes it
  auto boundAsTarget = [&]() {
    if(targetIsDepth)
      return Unwrap(m_pDevice->GetBoundDepthStencil()) == targetSurf;
    return targetIndex() >= 0;
  };

  // The draw being tested: its own state, saved to be put back, the parts of it read for the tests,
  // the colour shader of its vertex shader's model, and its parameters when it's split
  uint32_t curEvent = 0;
  D3D9DeviceState savedState;
  TestedState st;
  DrawParams dp;
  IDirect3DPixelShader9 *colourPS = NULL;
  bool queryFailed = false;

  auto beginDraw = [&](uint32_t eventId) {
    // a state block is being recorded: our state calls would go into it, so it can't be tested
    if(!canQuery || !m_pDevice->SaveReplayDrawState(savedState))
      return false;
    curEvent = eventId;
    st.Release();
    st.Read(dev);
    colourPS = D3D9BoundVertexShaderMajor(dev) >= 3 ? m_Overlay.colourPS3 : m_Overlay.colourPS2;
    queryFailed = false;
    return true;
  };

  auto endDraw = [&]() {
    m_pDevice->RestoreReplayDrawState(savedState);
    st.Release();
    dp.Release();
  };

  // draws the first prims primitives of the draw, or with ~0U the draw as it was recorded
  auto drawPart = [&](uint32_t prims) {
    if(prims == ~0U)
    {
      m_pDevice->ReplayLog(0, curEvent, eReplay_OnlyDraw);
    }
    else
    {
      const bool ownScene = SUCCEEDED(dev->BeginScene());
      dp.DrawPrefix(dev, prims);
      if(ownScene)
        dev->EndScene();
    }
  };

  // The samples the draw (or the first prims primitives of it) leaves at the pixel with the stages
  // up to s on. Nothing is written.
  auto samplesWith = [&](Stage s, uint32_t prims) -> DWORD {
    const bool shader = s >= Stage_Shader;
    const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    dev->SetPixelShader(shader ? st.ps : colourPS);
    dev->SetPixelShaderConstantF(0, shader ? st.psConst0 : white, 1);
    dev->SetRenderState(D3DRS_ALPHATESTENABLE, shader ? st.alphaTest : FALSE);
    // NVIDIA's alpha to coverage switch
    dev->SetRenderState(D3DRS_ADAPTIVETESS_Y, shader ? st.atoc : D3DFMT_UNKNOWN);

    dev->SetRenderState(D3DRS_CULLMODE, s >= Stage_Cull ? st.cull : D3DCULL_NONE);
    dev->SetRenderState(D3DRS_CLIPPLANEENABLE, s >= Stage_ClipPlanes ? st.clipPlanes : 0);
    dev->SetRenderState(D3DRS_MULTISAMPLEMASK, s >= Stage_SampleMask ? st.sampleMask : ~0U);
    dev->SetRenderState(D3DRS_ZENABLE, s >= Stage_Depth ? st.zenable : D3DZB_FALSE);
    dev->SetRenderState(D3DRS_STENCILENABLE, s >= Stage_Stencil ? st.stencil : FALSE);
    dev->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, s >= Stage_Stencil ? st.twoSided : FALSE);

    // never written
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_STENCILWRITEMASK, 0);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE1, 0);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE2, 0);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE3, 0);

    // the scissor test is decided on the CPU
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
    dev->SetScissorRect(&pixel);

    occlusion->Issue(D3DISSUE_BEGIN);
    drawPart(prims);
    occlusion->Issue(D3DISSUE_END);

    DWORD samples = 0;
    if(!WaitForQuery(occlusion, &samples, sizeof(samples)))
    {
      RDCWARN("Pixel history: no occlusion result for event %u", curEvent);
      queryFailed = true;
      // listed, and not failed
      return 1;
    }
    return samples;
  };

  // Whether the draw at eventId rasterises anything at the pixel, and if so, why its fragments
  // there all failed, in fails. Each stage of the pipeline is turned back on in order, and the
  // first after which nothing is left is the reason: culling, user clip planes, the scissor test,
  // the sample mask, the pixel shader (texkill) with the alpha test and alpha to coverage, the
  // depth test, then the stencil test. Nothing is written by these draws.
  auto testDraw = [&](uint32_t eventId, PixelModification &fails) {
    if(!beginDraw(eventId))
      return true;

    const bool hasDepthStencil = m_pDevice->GetBoundDepthStencil() != NULL;
    const bool touches = samplesWith(Stage_Rasterise, ~0U) > 0;

    if(touches && !queryFailed)
    {
      // only the first test that removes everything is the reason
      if(st.cull != D3DCULL_NONE && samplesWith(Stage_Cull, ~0U) == 0)
        fails.backfaceCulled = true;
      // no flag is closer for D3D9's user clip planes, which clip as the view volume does
      else if(st.clipPlanes != 0 && samplesWith(Stage_ClipPlanes, ~0U) == 0)
        fails.viewClipped = true;
      else if(st.scissorTest && !Contains(st.scissor, x, y))
        fails.scissorClipped = true;
      else if(st.sampleMask != ~0U && samplesWith(Stage_SampleMask, ~0U) == 0)
        fails.sampleMasked = true;
      else if(st.CanDiscard() && samplesWith(Stage_Shader, ~0U) == 0)
        fails.shaderDiscarded = true;
      else if(st.zenable != D3DZB_FALSE && hasDepthStencil && samplesWith(Stage_Depth, ~0U) == 0)
        fails.depthTestFailed = true;
      else if(st.stencil && hasDepthStencil && samplesWith(Stage_Stencil, ~0U) == 0)
        fails.stencilTestFailed = true;

      // a test whose query didn't come back isn't reported
      if(queryFailed)
        fails = PixelModification();
    }

    endDraw();

    return touches;
  };

  // whether a Clear at the current event covers the pixel
  auto clearCovers = [&](const D3D9WriteRegion &region) {
    D3DVIEWPORT9 vp = {};
    dev->GetViewport(&vp);
    if(x < vp.X || x >= vp.X + vp.Width || y < vp.Y || y >= vp.Y + vp.Height)
      return false;

    DWORD scissor = FALSE;
    dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissor);
    RECT rect = {};
    if(scissor && SUCCEEDED(dev->GetScissorRect(&rect)) && !Contains(rect, x, y))
      return false;

    if(region.rects.empty())
      return true;
    for(const RECT &r : region.rects)
      if(Contains(r, x, y))
        return true;
    return false;
  };

  bool warnedColour = false, warnedDepth = false, warnedRestore = false;

  // the pixel's colour (for colour targets) and depth and stencil (from ds, if there is one). raw
  // gets the depth as the depth stencil stores it.
  auto readValue = [&](ModificationValue &val, IDirect3DSurface9 *ds, uint32_t *raw) {
    RDCEraseEl(val.col);
    val.depth = -1.0f;
    val.stencil = -1;

    if(!targetIsDepth)
    {
      FloatVector v;
      if(reader.Read(dev, targetSurf, x, y, v))
      {
        val.col.floatValue[0] = v.x;
        val.col.floatValue[1] = v.y;
        val.col.floatValue[2] = v.z;
        val.col.floatValue[3] = v.w;
      }
      else if(!warnedColour)
      {
        RDCWARN("Pixel history: %s", reader.error.c_str());
        warnedColour = true;
      }
    }

    if(ds)
    {
      rdcstr err =
          m_pDevice->ReadDepthStencilPixel(ds, x, y, sub.sample, val.depth, val.stencil, raw);
      if(!err.empty())
      {
        // in use, but unknown
        val.depth = -2.0f;
        val.stencil = -2;
        if(!warnedDepth)
        {
          RDCWARN("Pixel history: %s", err.c_str());
          warnedDepth = true;
        }
      }
    }
  };

  // puts the pixel back as it was before the draw: the target's colour, kept by reader.Save, and
  // the depth stencil's
  auto restorePixel = [&](const PixelValues &pre, IDirect3DSurface9 *ds) {
    bool ok = targetIsDepth || reader.Restore(dev, targetSurf, x, y);
    if(ds)
    {
      rdcstr err = m_pDevice->WriteDepthStencilPixel(ds, x, y, pre.rawDepth,
                                                     uint32_t(RDCMAX(pre.v.stencil, 0)));
      if(!err.empty())
      {
        if(!warnedRestore)
          RDCWARN("Pixel history: %s", err.c_str());
        warnedRestore = true;
        ok = false;
      }
    }
    return ok;
  };

  // The output of the fragment the first prims primitives end with, drawn with the draw's own
  // state but blending off, colour writes on and the depth test ALWAYS writing depth, into the
  // float target at the target's index. fragRaw gets its depth as the depth stencil stores it.
  auto shaderOutput = [&](uint32_t prims, IDirect3DSurface9 *ds, ModificationValue &out,
                          uint32_t &fragRaw) {
    RDCEraseEl(out.col);
    out.depth = -1.0f;
    out.stencil = -1;
    fragRaw = 0;

    m_pDevice->RestoreReplayDrawState(savedState);

    const D3DRENDERSTATETYPE writeEnables[] = {D3DRS_COLORWRITEENABLE, D3DRS_COLORWRITEENABLE1,
                                               D3DRS_COLORWRITEENABLE2, D3DRS_COLORWRITEENABLE3};
    const int index = targetIsDepth ? -1 : targetIndex();
    const bool colour = index >= 0 && initShaderOut();
    if(colour)
    {
      // only the target's output is written, to the float target in its place
      dev->SetRenderTarget(DWORD(index), shaderOutRT);
      for(DWORD i = 1; i < D3D9_NUM_RENDER_TARGETS; i++)
        if(int(i) != index)
          dev->SetRenderTarget(i, NULL);
      for(int i = 0; i < D3D9_NUM_RENDER_TARGETS; i++)
        dev->SetRenderState(writeEnables[i], i == index ? 0xF : 0);
      // setting render target 0 resets the viewport
      dev->SetViewport(&savedState.Viewport);
    }
    else
    {
      for(int i = 0; i < D3D9_NUM_RENDER_TARGETS; i++)
        dev->SetRenderState(writeEnables[i], 0);
    }
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    if(ds)
    {
      dev->SetRenderState(D3DRS_ZENABLE, st.zenable == D3DZB_USEW ? D3DZB_USEW : D3DZB_TRUE);
      dev->SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS);
      dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
      dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
      dev->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, FALSE);
    }
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
    dev->SetScissorRect(&pixel);

    drawPart(prims);

    if(colour)
    {
      FloatVector v;
      if(shaderOutReader.Read(dev, shaderOutRT, x, y, v))
      {
        out.col.floatValue[0] = v.x;
        out.col.floatValue[1] = v.y;
        out.col.floatValue[2] = v.z;
        out.col.floatValue[3] = v.w;
      }
    }

    if(ds)
    {
      int32_t stencil = -1;
      if(m_pDevice->ReadDepthStencilPixel(ds, x, y, sub.sample, out.depth, stencil, &fragRaw).empty())
        // shaders don't output stencil
        out.stencil = stencil >= 0 ? -2 : -1;
      else
      {
        out.depth = -2.0f;
        out.stencil = -2;
      }
    }
  };

  // Splits a listed draw into its fragments at the pixel, in frags, with the pixel as pre before
  // it (and kept by reader.Save). Returns false to leave it one modification, drawMod. The pixel is
  // as it was before the draw afterwards. See the top of this file.
  auto splitDraw = [&](uint32_t eventId, const PixelModification &drawMod, const PixelValues &pre,
                       IDirect3DSurface9 *ds, rdcarray<PixelModification> &frags) {
    frags.clear();

    // removed before the shader, or not splittable
    if(drawMod.backfaceCulled || drawMod.viewClipped || drawMod.scissorClipped ||
       drawMod.sampleMasked || targetDesc.MultiSampleType != D3DMULTISAMPLE_NONE ||
       (!targetIsDepth && !canReadColour))
      return false;
    if(ds)
    {
      D3DSURFACE_DESC dsDesc = {};
      ds->GetDesc(&dsDesc);
      if(pre.v.depth < 0.0f || dsDesc.MultiSampleType != D3DMULTISAMPLE_NONE ||
         !WrappedD3DDevice9::CanRewriteDepthStencilPixel(dsDesc.Format))
        return false;
    }

    if(!beginDraw(eventId))
      return false;

    const bool depthIsFloat = [&]() {
      D3DSURFACE_DESC dsDesc = {};
      if(ds)
        ds->GetDesc(&dsDesc);
      return dsDesc.Format == D3DFMT_D32F_LOCKABLE;
    }();

    bool ok = dp.Init(m_pDevice, dev, eventId);
    const uint32_t total = ok ? dp.TotalPrimitives() : 0;

    // the fragments that reach the pixel shader, counted for the first n primitives
    auto reaching = [&](uint32_t n) -> DWORD {
      return n == 0 ? 0 : samplesWith(Stage_SampleMask, n);
    };

    // drawing all of it in parts has to reach what the draw does
    const DWORD count = ok ? reaching(total) : 0;
    if(ok && count != samplesWith(Stage_SampleMask, ~0U))
    {
      RDCWARN("Pixel history: event %u drawn in parts doesn't reach the pixel as it does", eventId);
      ok = false;
    }

    // which primitives reach it, by bisection
    rdcarray<uint32_t> prims;
    struct Range
    {
      uint32_t lo, hi;
      DWORD countLo, countHi;
    };
    rdcarray<Range> ranges;
    if(ok && count > 0)
      ranges.push_back({0, total, 0, count});
    while(!ranges.empty() && !queryFailed)
    {
      Range r = ranges.back();
      ranges.pop_back();
      if(r.countHi <= r.countLo)
        continue;
      if(r.hi - r.lo == 1)
      {
        // a primitive with more than one fragment here (lines of a wireframe triangle meeting at
        // the pixel) is one fragment, since they can't be told apart
        prims.push_back(r.lo);
        continue;
      }
      const uint32_t mid = r.lo + (r.hi - r.lo) / 2;
      const DWORD countMid = reaching(mid);
      // the first half is taken next, so they come out in order
      ranges.push_back({mid, r.hi, countMid, r.countHi});
      ranges.push_back({r.lo, mid, r.countLo, countMid});
    }
    ok = ok && !queryFailed && !prims.empty();

    if(ok && prims.size() > MaxFragments)
    {
      const uint32_t last = prims.back();
      prims.resize(MaxFragments - 1);
      prims.push_back(last);
    }

    const bool single = prims.size() == 1;
    // the counts of the fragment before, with the shader and with everything
    DWORD shaderBefore = 0, passedBefore = 0;
    PixelValues before = pre;

    for(size_t k = 0; ok && k < prims.size(); k++)
    {
      const uint32_t upTo = prims[k] + 1;

      PixelModification frag = drawMod;
      frag.fragIndex = uint32_t(k);
      // the primitive in its instance, as SV_PrimitiveID counts
      frag.primitiveID = prims[k] % dp.primCount;

      PixelValues after;
      bool discarded = drawMod.shaderDiscarded, passed = drawMod.Passed();

      if(!single)
      {
        // whether the shader kept it
        if(st.CanDiscard())
        {
          m_pDevice->RestoreReplayDrawState(savedState);
          const DWORD kept = samplesWith(Stage_Shader, upTo);
          discarded = kept == shaderBefore;
          shaderBefore = kept;
        }
        else
        {
          discarded = false;
        }

        // the target after it, from the pixel as it was before the draw
        ok = restorePixel(pre, ds);
        m_pDevice->RestoreReplayDrawState(savedState);
        dev->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
        dev->SetScissorRect(&pixel);
        occlusion->Issue(D3DISSUE_BEGIN);
        drawPart(upTo);
        occlusion->Issue(D3DISSUE_END);
        DWORD passing = 0;
        ok = ok && WaitForQuery(occlusion, &passing, sizeof(passing));
        passed = !discarded && passing > passedBefore;
        passedBefore = passing;

        readValue(after.v, ds, &after.rawDepth);
        frag.preMod = before.v;
        frag.postMod = after.v;
      }

      uint32_t fragRaw = 0;
      if(discarded)
      {
        RDCEraseEl(frag.shaderOut.col);
        frag.shaderOut.depth = -1.0f;
        frag.shaderOut.stencil = -1;
      }
      else
      {
        shaderOutput(upTo, ds, frag.shaderOut, fragRaw);
      }

      if(!single)
      {
        frag.backfaceCulled = frag.viewClipped = frag.scissorClipped = frag.sampleMasked = false;
        frag.shaderDiscarded = discarded;
        frag.depthTestFailed = frag.stencilTestFailed = false;
        if(!discarded && !passed)
        {
          // the depth test comes first: the stencil test failed if the depth test would pass
          if(st.zenable != D3DZB_FALSE && ds &&
             !DepthTestPasses(st.zfunc, fragRaw, before.rawDepth, depthIsFloat))
            frag.depthTestFailed = true;
          else if(st.stencil && ds)
            frag.stencilTestFailed = true;
          else
            frag.depthTestFailed = true;
        }
        before = after;
      }

      frags.push_back(frag);
    }

    ok = ok && !queryFailed;

    // the event itself is replayed from the pixel as it was
    if(!prims.empty())
      ok = restorePixel(pre, ds) && ok;

    endDraw();

    if(!ok)
      frags.clear();
    return ok;
  };

  // events before this have been replayed
  uint32_t replayedTo = 0;

  for(const EventUsage &use : events)
  {
    const uint32_t eventId = use.eventId;
    const ActionDescription *action = m_pDevice->GetAction(eventId);
    if(action == NULL)
      continue;

    m_pDevice->ReplayLog(replayedTo, eventId, eReplay_WithoutDraw);
    // the event itself is replayed below if it wrote the pixel, otherwise with the next range
    replayedTo = eventId;

    const D3D9WriteRegion *region = m_pDevice->GetWriteRegion(eventId);

    bool written = false, clear = false, direct = false, draw = false;
    // why a draw's fragments at the pixel failed, if they all did
    PixelModification fails = {};

    if(region && region->clear)
    {
      clear = true;
      const DWORD flags = targetIsDepth ? (D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL) : D3DCLEAR_TARGET;
      written = (region->clearFlags & flags) && boundAsTarget() && clearCovers(*region);
    }
    else if(action->flags & ActionFlags::Drawcall)
    {
      draw = true;
      written = boundAsTarget() && testDraw(eventId, fails);
    }
    else if(action->flags &
            (ActionFlags::Clear | ActionFlags::Copy | ActionFlags::Resolve | ActionFlags::GenMips))
    {
      // ColorFill, the copies and GenerateMipSubLevels, into their destination
      clear = bool(action->flags & ActionFlags::Clear);
      direct = !clear;
      if(action->copyDestination == target)
      {
        if(action->flags & ActionFlags::GenMips)
        {
          // every level but the top one
          written = sub.mip > 0;
        }
        else if(region)
        {
          // ColorFill, StretchRect, UpdateSurface: one subresource, a rectangle of it
          const Subresource &dst = action->copyDestinationSubresource;
          if(dst.mip == sub.mip && dst.slice == sub.slice)
            for(const RECT &r : region->rects)
              written |= Contains(r, x, y);
        }
        else
        {
          // UpdateTexture copies every level, GetRenderTargetData a whole surface
          written = true;
        }
      }
    }

    if(!written)
      continue;

    PixelModification mod = fails;
    mod.eventId = eventId;
    mod.directShaderWrite = direct;
    mod.unboundPS = false;
    mod.fragIndex = 0;
    mod.primitiveID = ~0U;

    // a depth target's own values, or a colour target's with the bound depth stencil's for draws.
    // A colour clear has no depth, as on D3D11.
    IDirect3DSurface9 *ds = NULL;
    if(targetIsDepth)
      ds = targetSurf;
    else if(draw)
      ds = Unwrap(m_pDevice->GetBoundDepthStencil());

    PixelValues pre;
    readValue(mod.preMod, ds, &pre.rawDepth);
    pre.v = mod.preMod;

    // a draw's fragments, when it's split into them
    rdcarray<PixelModification> frags;
    if(draw && (targetIsDepth || reader.Save(dev, targetSurf, x, y)))
      splitDraw(eventId, mod, pre, ds, frags);

    m_pDevice->ReplayLog(0, eventId, eReplay_OnlyDraw);
    replayedTo = eventId + 1;

    readValue(mod.postMod, ds, NULL);

    // what a clear or copy writes is its result
    if(!draw)
      mod.shaderOut = mod.postMod;
    else
      mod.shaderOut.SetInvalid();

    if(frags.empty())
    {
      history.push_back(mod);
    }
    else
    {
      // a single fragment is the draw. Otherwise the last one's value is the draw's.
      if(frags.size() == 1)
        frags[0].preMod = mod.preMod;
      frags.back().postMod = mod.postMod;
      history.append(frags);
    }
  }

  SAFE_RELEASE(occlusion);
  reader.Release();
  shaderOutReader.Release();
  SAFE_RELEASE(shaderOutRT);
  SAFE_RELEASE(targetSurf);

  // the replay controller replays to its event afterwards
  return history;
}
