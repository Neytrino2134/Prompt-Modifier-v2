#include "rendering/ShaderManager.h"
#include "canvas/NodeVisualGeometry.h"
#include <cassert>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

// Render production HLSL through D3D11 WARP and inspect pixels, including in Release.
int main() {
    using namespace Rendering;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &ctx)));
    ShaderManager shaders;
    assert(shaders.initialize(device.Get()));
    constexpr UINT w = 128, h = 96;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = w; desc.Height = h; desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    std::vector<uint32_t> checker(w*h);
    for (UINT y=0; y<h; ++y) for (UINT x=0; x<w; ++x)
        checker[y*w+x] = ((x/4+y/4)%2) ? 0xffffffff : 0xff000000;
    D3D11_SUBRESOURCE_DATA data{checker.data(), w*4, 0};
    ComPtr<ID3D11Texture2D> background, target, staging;
    ComPtr<ID3D11ShaderResourceView> srv;
    assert(SUCCEEDED(device->CreateTexture2D(&desc, &data, &background)));
    assert(SUCCEEDED(device->CreateShaderResourceView(background.Get(), nullptr, &srv)));
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    assert(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &target)));
    ComPtr<ID3D11RenderTargetView> rtv;
    assert(SUCCEEDED(device->CreateRenderTargetView(target.Get(), nullptr, &rtv)));
    ComPtr<ID3D11Texture2D> blurTextures[2];
    ComPtr<ID3D11ShaderResourceView> blurViews[2];
    ComPtr<ID3D11RenderTargetView> blurTargets[2];
    desc.Width = w/2; desc.Height = h/2;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    for (int i=0; i<2; ++i) {
        assert(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&blurTextures[i])));
        assert(SUCCEEDED(device->CreateShaderResourceView(blurTextures[i].Get(),nullptr,&blurViews[i])));
        assert(SUCCEEDED(device->CreateRenderTargetView(blurTextures[i].Get(),nullptr,&blurTargets[i])));
    }
    desc.Width = w; desc.Height = h;
    desc.BindFlags = 0; desc.Usage = D3D11_USAGE_STAGING; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    assert(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)));
    Vertex2D vertices[] = {{{0,0},{0,0}},{{w,0},{1,0}},{{0,h},{0,1}},
                           {{w,0},{1,0}},{{w,h},{1,1}},{{0,h},{0,1}}};
    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = sizeof(vertices); bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vertexData{vertices,0,0};
    ComPtr<ID3D11Buffer> vb;
    assert(SUCCEEDED(device->CreateBuffer(&bd, &vertexData, &vb)));
    UINT stride=sizeof(Vertex2D), offset=0;
    auto* vertexBuffer=vb.Get();
    ctx->IASetVertexBuffers(0,1,&vertexBuffer,&stride,&offset);
    ctx->IASetInputLayout(shaders.getInputLayout());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(shaders.getScreenVS(),nullptr,0);
    ctx->PSSetShader(shaders.getGlassPS(),nullptr,0);
    D3D11_VIEWPORT vp{0,0,float(w),float(h),0,1};
    ctx->RSSetViewports(1,&vp);
    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode=D3D11_FILL_SOLID; rd.CullMode=D3D11_CULL_NONE; rd.DepthClipEnable=TRUE;
    ComPtr<ID3D11RasterizerState> rasterizer;
    assert(SUCCEEDED(device->CreateRasterizerState(&rd,&rasterizer)));
    ctx->RSSetState(rasterizer.Get());
    D3D11_SAMPLER_DESC sd{};
    sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD=D3D11_FLOAT32_MAX;
    ComPtr<ID3D11SamplerState> sampler;
    assert(SUCCEEDED(device->CreateSamplerState(&sd,&sampler)));
    auto* sampleState=sampler.Get();
    ctx->PSSetSamplers(0,1,&sampleState);
    auto* backgroundView=srv.Get();
    ctx->PSSetShaderResources(0,1,&backgroundView);
    ScreenBuffer screen{{float(w),float(h)},{0,0}};
    shaders.updateScreenBuffer(ctx.Get(),screen);
    auto* screenBuffer=shaders.getScreenConstantBuffer();
    auto* glassBuffer=shaders.getGlassConstantBuffer();
    ctx->VSSetConstantBuffers(0,1,&screenBuffer);
    ctx->PSSetConstantBuffers(0,1,&screenBuffer);
    ctx->PSSetConstantBuffers(1,1,&glassBuffer);
    GlassBuffer glass{};
    glass.rectSize={float(w),float(h)}; glass.cornerRadius=16;
    glass.backdropEnabled=1;
    std::vector<uint8_t> lastRow(w*4);
    auto render=[&]() {
        ID3D11ShaderResourceView* none=nullptr;
        ctx->PSSetShaderResources(0,1,&none);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        if (glass.blurRadius>0) {
            D3D11_VIEWPORT blurViewport{0,0,float(w/2),float(h/2),0,1};
            ctx->RSSetViewports(1,&blurViewport);
            ctx->PSSetShader(shaders.getBlurPS(),nullptr,0);
            for (int i=0;i<2;++i) {
                ctx->PSSetShaderResources(0,1,&none);
                auto* blurTarget=blurTargets[i].Get();
                ctx->OMSetRenderTargets(1,&blurTarget,nullptr);
                auto* source=i==0?srv.Get():blurViews[0].Get();
                ctx->PSSetShaderResources(0,1,&source);
                glass.blurDirection=i==0?DirectX::XMFLOAT2(1,0):DirectX::XMFLOAT2(0,1);
                shaders.updateGlassBuffer(ctx.Get(),glass);
                ctx->Draw(6,0);
            }
        }
        ctx->PSSetShaderResources(0,1,&none);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        ctx->RSSetViewports(1,&vp);
        auto* source=glass.blurRadius>0?blurViews[1].Get():srv.Get();
        ctx->PSSetShaderResources(0,1,&source);
        ctx->PSSetShader(shaders.getGlassPS(),nullptr,0);
        const float clear[4]={0,0,0,1};
        ctx->ClearRenderTargetView(rtv.Get(),clear);
        auto* output=rtv.Get(); ctx->OMSetRenderTargets(1,&output,nullptr);
        shaders.updateGlassBuffer(ctx.Get(),glass);
        ctx->Draw(6,0);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        ctx->CopyResource(staging.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        assert(SUCCEEDED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)));
        const auto* row=static_cast<const uint8_t*>(mapped.pData)+mapped.RowPitch*48;
        std::copy(row,row+w*4,lastRow.begin());
        const int red=row[64*4];
        assert(static_cast<const uint8_t*>(mapped.pData)[0]==0); // rounded corner
        ctx->Unmap(staging.Get(),0);
        return red;
    };
    const int sharp=render();
    glass.blurRadius=18;
    const int blurred=render();
    assert(blurred>60 && blurred<195); // backdrop is present and fine checker details are blurred
    assert(std::abs(blurred-sharp)>30);
    // A one-pixel line must turn into a continuous bell, not repeated displaced lines.
    auto impulse=checker;
    for (UINT y=0;y<h;++y) for (UINT x=0;x<w;++x)
        impulse[y*w+x]=x==64?0xffffffff:0xff000000;
    ID3D11ShaderResourceView* none=nullptr;
    ctx->PSSetShaderResources(0,1,&none);
    ctx->UpdateSubresource(background.Get(),0,nullptr,impulse.data(),w*4,0);
    const int peak=render();
    assert(peak>5 && peak<40);
    assert(lastRow[52*4]>0 && lastRow[56*4]>lastRow[52*4]);
    for (UINT x=46;x<64;++x) assert(lastRow[(x+1)*4]>=lastRow[x*4]);
    ctx->UpdateSubresource(background.Get(),0,nullptr,checker.data(),w*4,0);
    glass.shimmerStrength=0.3f; glass.timeSeconds=4;
    const int shimmer=render();
    assert(shimmer>blurred+15); // moving highlight actually affects GPU output
    // Mirroring panel-local UVs preserves its rounded shape but must not mirror
    // the shared window-space light field. Inspect the entire centre scanline.
    const auto globalShimmer=lastRow;
    for(auto& vertex:vertices)vertex.uv.x=1.f-vertex.uv.x;
    ctx->UpdateSubresource(vb.Get(),0,nullptr,vertices,0,0);
    render();
    for(size_t i=0;i<lastRow.size();++i)assert(std::abs(int(lastRow[i])-int(globalShimmer[i]))<=1);
    for(auto& vertex:vertices)vertex.uv.x=1.f-vertex.uv.x;
    ctx->UpdateSubresource(vb.Get(),0,nullptr,vertices,0,0);
    glass.shimmerStrength=0;glass.timeSeconds=1;render();const auto disabledShimmer=lastRow;
    glass.timeSeconds=7;render();assert(lastRow==disabledShimmer);
    // Notification fade modulates coverage in both production materials.
    for(bool frosted:{false,true}) {
        glass.backdropEnabled=frosted?1.f:0.f;glass.blurRadius=frosted?18.f:0.f;
        glass.topColor.w=glass.bottomColor.w=1.f;
        glass.blurPadding.x=0;render();const int opaque=lastRow[64*4+3];
        glass.blurPadding.x=.5f;render();const int half=lastRow[64*4+3];
        glass.blurPadding.x=1.f;render();const int invisible=lastRow[64*4+3];
        assert(opaque>250 && half>120 && half<135 && invisible==0);
    }
    glass.blurPadding.x=0;
    D3D11_TEXTURE2D_DESC lodDesc{};
    lodDesc.Width=512; lodDesc.Height=384; lodDesc.MipLevels=3; lodDesc.ArraySize=1;
    lodDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM; lodDesc.SampleDesc.Count=1;
    lodDesc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    std::vector<uint32_t> levels[3];
    D3D11_SUBRESOURCE_DATA levelData[3]{};
    const uint32_t colors[]{0xff0000ff,0xff00ff00,0xffff0000}; // red original, green mip 1, blue mip 2
    for(int level=0;level<3;++level) {
        levels[level].assign((512>>level)*(384>>level),colors[level]);
        levelData[level].pSysMem=levels[level].data(); levelData[level].SysMemPitch=(512>>level)*4;
    }
    ComPtr<ID3D11Texture2D> lodTexture;
    ComPtr<ID3D11ShaderResourceView> lodView;
    assert(SUCCEEDED(device->CreateTexture2D(&lodDesc,levelData,&lodTexture)));
    assert(SUCCEEDED(device->CreateShaderResourceView(lodTexture.Get(),nullptr,&lodView)));
    auto* quadBuffer=shaders.getQuadConstantBuffer();
    ctx->PSSetConstantBuffers(1,1,&quadBuffer);
    ctx->PSSetShader(shaders.getOriginalImagePS(),nullptr,0);
    for(float zoom : {0.25f,1.0f,2.0f,3.0f}) {
        auto* photo=lodView.Get(); ctx->PSSetShaderResources(0,1,&photo);
        auto* output=rtv.Get(); ctx->OMSetRenderTargets(1,&output,nullptr);
        QuadBuffer quad{}; quad.fillColor={1,1,1,1}; quad.imageZoom=zoom;
        shaders.updateQuadBuffer(ctx.Get(),quad);
        ctx->Draw(6,0);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        ctx->CopyResource(staging.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE pixel{};
        assert(SUCCEEDED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&pixel)));
        const auto* center=static_cast<const uint8_t*>(pixel.pData)+pixel.RowPitch*48+64*4;
        if(zoom>=1) assert(center[0]>250 && center[2]<5); // source level 0 at 100/200/300%
        else assert(center[2]>250 && center[0]<5); // smaller mip on zoom-out
        ctx->Unmap(staging.Get(),0);
    }
    // Production GPU node outlines must leave the photo/content interior transparent.
    ctx->PSSetShader(shaders.getQuadPS(),nullptr,0);ctx->RSSetViewports(1,&vp);
    for(float outlineMode:{-1.f,-2.f}) for(bool glow:{false,true}) {
        QuadBuffer quad{};quad.quadSize={float(w),float(h)};quad.borderColor={0,0.82f,1,1};
        quad.borderWidth=1.8f;quad.isSelected=1;quad.imageZoom=outlineMode;
        quad.padding[0]=Canvas::NodeVisualGeometry::frameRadius;
        quad.padding[1]=Canvas::NodeVisualGeometry::frameInset;
        quad.padding[2]=glow?1.f:0.f;
        shaders.updateQuadBuffer(ctx.Get(),quad);
        const float clear[4]{};ctx->ClearRenderTargetView(rtv.Get(),clear);
        auto* output=rtv.Get();ctx->OMSetRenderTargets(1,&output,nullptr);ctx->Draw(6,0);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);ctx->CopyResource(staging.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE pixels{};assert(SUCCEEDED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&pixels)));
        const auto* bytes=static_cast<const uint8_t*>(pixels.pData);
        assert(bytes[3]==0 && bytes[48*pixels.RowPitch+64*4+3]==0);
        const auto* edge=outlineMode==-1 ? bytes+2*pixels.RowPitch+64*4 : bytes+48*pixels.RowPitch+18*4;
        assert(edge[2]>240 && edge[3]>100);
        if(outlineMode==-1.f) {
            const auto haloAlpha=bytes[64*4+3];
            if(glow)assert(haloAlpha>0);else assert(haloAlpha==0);
        }
        ctx->Unmap(staging.Get(),0);
    }
    // Production procedural port shader at 100%, 200%, 300%, normal and hovered.
    ctx->PSSetShader(shaders.getPortPS(), nullptr, 0);
    ctx->PSSetShaderResources(0, 1, &none); // ports must not depend on a bitmap texture
    for (bool hovered : {false, true}) for (int zoom : {1, 2, 3}) {
        const UINT size = (hovered ? 26 : 17) * zoom;
        D3D11_VIEWPORT portViewport{0, 0, float(size), float(size), 0, 1};
        ctx->RSSetViewports(1, &portViewport);
        QuadBuffer quad{}; quad.fillColor = {1, 1, 1, 1}; quad.borderWidth = hovered ? 1.0f : 0.0f;
        shaders.updateQuadBuffer(ctx.Get(), quad);
        const float clear[4]{};
        ctx->ClearRenderTargetView(rtv.Get(), clear);
        auto* output = rtv.Get(); ctx->OMSetRenderTargets(1, &output, nullptr);
        ctx->Draw(6, 0);
        ctx->OMSetRenderTargets(0, nullptr, nullptr);
        ctx->CopyResource(staging.Get(), target.Get());
        D3D11_MAPPED_SUBRESOURCE pixels{};
        assert(SUCCEEDED(ctx->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &pixels)));
        const auto* bytes = static_cast<const uint8_t*>(pixels.pData);
        assert(bytes[3] == 0); // outside circle
        const auto* center = bytes + (size/2)*pixels.RowPitch + (size/2)*4;
        assert(center[0] == 255 && center[3] == 255); // opaque inner circle
        int antialiasedPixels = 0;
        for (UINT y=0; y<size; ++y) for (UINT x=0; x<size; ++x) {
            const auto alpha = bytes[y*pixels.RowPitch+x*4+3];
            if (alpha>0 && alpha<255) ++antialiasedPixels;
        }
        assert(antialiasedPixels > 0); // subpixel coverage at each zoom, including hover at 300%
        ctx->Unmap(staging.Get(), 0);
    }
    std::cout << "PASS: analytic socket antialiasing at 100/200/300 percent, including hover\n";
    std::cout << "PASS: original image LOD at 100/200/300 percent and zoom-out mips\n";
    std::cout << "PASS: glass backdrop, blur, rounded coverage, animated highlight\n";
}
