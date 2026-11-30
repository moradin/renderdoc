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

#pragma once

#include "d3d9_device.h"

// A draw's parameters, read from its chunk, and its instancing, to draw parts of it on the real
// device with the draw's own state: pixel history (6.4) finds the primitive of each fragment with
// them, and DebugPixel (6.5) draws up to the primitive it's asked for. Parts drawn from the draw's
// first vertex draw what the whole draw does there, bit for bit, keeping strips' windings, and one
// instance drawn alone with the instance streams moved on to it is the same instance (measured in
// 6.1, test_reports/d3d9_step6_1_native_probe.md).
struct D3D9DrawParts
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

  D3D9DrawParts() = default;
  D3D9DrawParts(const D3D9DrawParts &) = delete;
  D3D9DrawParts &operator=(const D3D9DrawParts &) = delete;
  ~D3D9DrawParts() { Release(); }

  // reads the draw at eventId, with the device at its state. False if it can't be drawn in parts:
  // patches, or a UP draw whose data wasn't kept.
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
      for(UINT s : indexedStreams)
        dev->SetStreamSourceFreq(s, D3DSTREAMSOURCE_INDEXEDDATA | instances);
    }
    if(rest > 0 && whole < instances)
      DrawInstance(dev, whole, rest);
  }

  // Draws the first prims primitives of one instance alone, with the instance data moved on to it
  void DrawInstance(IDirect3DDevice9 *dev, uint32_t instance, uint32_t prims) const
  {
    if(prims == 0)
      return;
    if(instances <= 1)
    {
      DrawPart(dev, RDCMIN(prims, primCount));
      return;
    }

    for(UINT s : indexedStreams)
      dev->SetStreamSourceFreq(s, D3DSTREAMSOURCE_INDEXEDDATA | 1);
    for(const InstanceStream &is : instanceStreams)
      dev->SetStreamSource(is.stream, is.vb, is.offset + (instance / is.divisor) * is.stride,
                           is.stride);
    DrawPart(dev, RDCMIN(prims, primCount));
    for(const InstanceStream &is : instanceStreams)
      dev->SetStreamSource(is.stream, is.vb, is.offset, is.stride);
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

private:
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
};
