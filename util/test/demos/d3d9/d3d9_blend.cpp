/******************************************************************************
 * The MIT License (MIT)
 *
 * Copyright (c) 2025-2026 Baldur Karlsson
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

#include "d3d9_test.h"

#define CHECK_HR(expr)                                    \
  do                                                      \
  {                                                       \
    HRESULT check_hr = (expr);                            \
    if(FAILED(check_hr))                                  \
      TEST_ERROR("%s failed: %x", #expr, (UINT)check_hr); \
  } while(0)

// D3D12_Blend for D3D9: the same triangle drawn repeatedly, additively blended into a float
// target, to test pixel history's fragments within a draw.
RD_TEST(D3D9_Blend, D3D9GraphicsTest)
{
  static constexpr const char *Description =
      "Draws a triangle repeatedly to test blending within a single drawcall";

  // the colour goes through a texture coordinate, at full precision
  const std::string vertex = R"EOSHADER(

float4 main(float3 pos : POSITION, float4 col : COLOR0, out float4 outCol : TEXCOORD0) : POSITION
{
  outCol = col;
  return float4(pos, 1.0f);
}

)EOSHADER";

  const std::string pixel = R"EOSHADER(

float4 main(float4 col : TEXCOORD0) : COLOR0
{
  return col;
}

)EOSHADER";

  const DefaultA2V TemplateTriangleRed[3] = {
      {Vec3f(-0.5f, -0.5f, 0.0f), Vec4f(1 / 255.f, 0.0f, 0.0f, 1.0f), Vec2f(0.0f, 0.0f)},
      {Vec3f(0.0f, 0.5f, 0.0f), Vec4f(1 / 255.f, 0.0f, 0.0f, 1.0f), Vec2f(0.0f, 1.0f)},
      {Vec3f(0.5f, -0.5f, 0.0f), Vec4f(1 / 255.f, 0.0f, 0.0f, 1.0f), Vec2f(1.0f, 0.0f)},
  };
  const int TRIANGLES_RED_INDEX = 0;
  const int NUM_TRIANGLES_RED = 16;
  const DefaultA2V TemplateTriangleGreen[3] = {
      {Vec3f(-0.5f, -0.5f, 0.0f), Vec4f(0.0f, 1 / 255.f, 0.0f, 1.0f), Vec2f(0.0f, 0.0f)},
      {Vec3f(0.0f, 0.5f, 0.0f), Vec4f(0.0f, 1 / 255.f, 0.0f, 1.0f), Vec2f(0.0f, 1.0f)},
      {Vec3f(0.5f, -0.5f, 0.0f), Vec4f(0.0f, 1 / 255.f, 0.0f, 1.0f), Vec2f(1.0f, 0.0f)},
  };
  const int TRIANGLES_GREEN_INDEX = TRIANGLES_RED_INDEX + NUM_TRIANGLES_RED;
  const int NUM_TRIANGLES_GREEN = 255;
  const DefaultA2V TemplateTriangleBlue[3] = {
      {Vec3f(-0.5f, -0.5f, 0.0f), Vec4f(0.0f, 0.0f, 1 / 255.f, 1.0f), Vec2f(0.0f, 0.0f)},
      {Vec3f(0.0f, 0.5f, 0.0f), Vec4f(0.0f, 0.0f, 1 / 255.f, 1.0f), Vec2f(0.0f, 1.0f)},
      {Vec3f(0.5f, -0.5f, 0.0f), Vec4f(0.0f, 0.0f, 1 / 255.f, 1.0f), Vec2f(1.0f, 0.0f)},
  };
  const int TRIANGLES_BLUE_INDEX = TRIANGLES_GREEN_INDEX + NUM_TRIANGLES_GREEN;
  const int NUM_TRIANGLES_BLUE = 512;

  const int NUM_TRIANGLES_TOTAL = TRIANGLES_BLUE_INDEX + NUM_TRIANGLES_BLUE;

  int main()
  {
    // initialise, create window, create device, etc
    if(!Init())
      return 3;

    std::vector<DefaultA2V> triangles;
    triangles.reserve(3 * NUM_TRIANGLES_TOTAL);
    for(int i = 0; i < NUM_TRIANGLES_RED; i++)
    {
      triangles.push_back(TemplateTriangleRed[0]);
      triangles.push_back(TemplateTriangleRed[1]);
      triangles.push_back(TemplateTriangleRed[2]);
    }
    for(int i = 0; i < NUM_TRIANGLES_GREEN; i++)
    {
      triangles.push_back(TemplateTriangleGreen[0]);
      triangles.push_back(TemplateTriangleGreen[1]);
      triangles.push_back(TemplateTriangleGreen[2]);
    }
    for(int i = 0; i < NUM_TRIANGLES_BLUE; i++)
    {
      triangles.push_back(TemplateTriangleBlue[0]);
      triangles.push_back(TemplateTriangleBlue[1]);
      triangles.push_back(TemplateTriangleBlue[2]);
    }

    IDirect3DVertexBuffer9Ptr vb =
        MakeVB(triangles.data(), UINT(triangles.size() * sizeof(DefaultA2V)));

    IDirect3DTexture9Ptr img;
    CHECK_HR(dev->CreateTexture(screenWidth, screenHeight, 1, D3DUSAGE_RENDERTARGET,
                                D3DFMT_A32B32G32R32F, D3DPOOL_DEFAULT, &img, NULL));
    IDirect3DSurface9Ptr imgSurf;
    CHECK_HR(img->GetSurfaceLevel(0, &imgSurf));

    IDirect3DSurface9Ptr bbSurf;
    CHECK_HR(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bbSurf));
    D3DSURFACE_DESC bbDesc = {};
    bbSurf->GetDesc(&bbDesc);
    const bool showResult = SUCCEEDED(d3d->CheckDeviceFormatConversion(
        D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_A32B32G32R32F, bbDesc.Format));

    IDirect3DVertexShader9Ptr vs = CreateVS(Compile(vertex, "main", "vs_3_0"));
    IDirect3DPixelShader9Ptr ps = CreatePS(Compile(pixel, "main", "ps_3_0"));

    while(Running())
    {
      dev->SetRenderTarget(0, bbSurf);
      dev->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_COLORVALUE(0.2f, 0.2f, 0.2f, 1.0f), 1.0f, 0);

      dev->BeginScene();

      pushMarker("Clear");
      dev->SetRenderTarget(0, imgSurf);
      dev->SetDepthStencilSurface(NULL);
      dev->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_COLORVALUE(0.0f, 0.0f, 0.0f, 1.0f), 1.0f, 0);
      popMarker();

      dev->SetVertexDeclaration(defaultDecl);
      dev->SetStreamSource(0, vb, 0, sizeof(DefaultA2V));
      dev->SetVertexShader(vs);
      dev->SetPixelShader(ps);

      dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
      dev->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
      dev->SetRenderState(D3DRS_LIGHTING, FALSE);

      // D3D12_Blend's blend state: colour added, alpha the source's
      dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
      dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
      dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
      dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
      dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, TRUE);
      dev->SetRenderState(D3DRS_SRCBLENDALPHA, D3DBLEND_ONE);
      dev->SetRenderState(D3DRS_DESTBLENDALPHA, D3DBLEND_ZERO);
      dev->SetRenderState(D3DRS_BLENDOPALPHA, D3DBLENDOP_ADD);

      pushMarker("Red: groups of repeated draws");
      for(int i = 1; i <= NUM_TRIANGLES_RED; i *= 2)
      {
        dev->DrawPrimitive(D3DPT_TRIANGLELIST, 3 * TRIANGLES_RED_INDEX, i);
      }
      setMarker("End of red");
      popMarker();
      pushMarker("Green: 255 (the maximum we can handle) in a single drawcall");
      dev->DrawPrimitive(D3DPT_TRIANGLELIST, 3 * TRIANGLES_GREEN_INDEX, NUM_TRIANGLES_GREEN);
      popMarker();
      pushMarker("Blue: 512 (more than the maximum) in a single drawcall");
      dev->DrawPrimitive(D3DPT_TRIANGLELIST, 3 * TRIANGLES_BLUE_INDEX, NUM_TRIANGLES_BLUE);
      popMarker();

      pushMarker("Clear");
      dev->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_COLORVALUE(0.0f, 0.0f, 0.0f, 1.0f), 1.0f, 0);
      popMarker();

      pushMarker("All of the above in a single drawcall");
      dev->DrawPrimitive(D3DPT_TRIANGLELIST, 3 * TRIANGLES_RED_INDEX, NUM_TRIANGLES_TOTAL);
      popMarker();

      setMarker("Test End");

      dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
      dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);

      // shown in the back buffer, where the GPU converts it
      if(showResult)
        dev->StretchRect(imgSurf, NULL, bbSurf, NULL, D3DTEXF_POINT);

      dev->EndScene();

      Present();
    }

    return 0;
  }
};

REGISTER_TEST();
