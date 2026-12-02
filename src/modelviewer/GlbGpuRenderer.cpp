#include "GlbProjection.h"

#ifdef Q_OS_WIN
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstring>
#include <limits>
#include <mutex>

namespace ModelViewer {
namespace {
using Microsoft::WRL::ComPtr;
using namespace Services;

const char shaders[] = R"(
cbuffer Scene : register(b0) {
    float4x4 projection;
    float4x4 rotation;
    float4 tint;
    float4 material;
    float4 backCenter; // rgb + viewport aspect
    float4 backEdge;
};
Texture2D colorTexture : register(t0);
Texture2D surfaceTexture : register(t1);
SamplerState colorSampler : register(s0);
struct Vertex { float3 pos : POSITION; float3 normal : NORMAL; float2 uv : TEXCOORD; };
struct Pixel { float4 pos : SV_Position; float3 normal : NORMAL; float2 uv : TEXCOORD; float3 world : POSITION; };
Pixel vs(Vertex v) {
    Pixel p;
    p.pos = mul(projection, float4(v.pos, 1));
    p.normal = mul(rotation, float4(v.normal, 0)).xyz;
    p.world = mul(rotation, float4(v.pos, 1)).xyz;
    p.uv = v.uv;
    return p;
}
float4 ps(Pixel p) : SV_Target {
    float4 color = colorTexture.Sample(colorSampler,p.uv) * tint;
    clip(color.a - max(.001, material.z));
    float3 n = p.normal;
    if(dot(n,n) < .00001) {
        n = normalize(cross(ddx(p.world), ddy(p.world)));
        if (n.z > 0) n = -n;
    } else {
        n = normalize(n);
    }
    // Stylized look: albedo-led, soft wrapped key light, bright hemisphere fill, warm saturated
    // shadows and almost no gloss. Lighting runs in linear space; the target is sRGB-encoded.
    float3 albedo = pow(saturate(color.rgb), 2.2);
    float4 surface = surfaceTexture.Sample(colorSampler,p.uv);
    float metallic = saturate(material.x * surface.b), roughness = saturate(material.y * surface.g);
    float3 key = normalize(float3(.35,.75,-.55));
    float wrap = saturate((dot(n, key) + .6) / 1.6);
    float3 fill = lerp(float3(.40,.37,.34), float3(.60,.62,.66), n.y * .5 + .5);
    float3 rgb = albedo * lerp(1, .55, metallic) * (fill * .55 + wrap * wrap * float3(.78,.75,.71));
    float luma = dot(rgb, float3(.2126,.7152,.0722));
    rgb = max(0, lerp(luma.xxx, rgb, 1 + .35 * (1 - wrap)));
    float gloss = pow(saturate(dot(n, normalize(key + float3(0,0,-1)))), lerp(80, 8, roughness));
    rgb += gloss * lerp(.05, .0, roughness) * lerp(float3(1,1,1), albedo * 4, metallic);
    return float4(pow(saturate(rgb * material.w), 1 / 2.2), 1);
}
float4 backVs(uint id : SV_VertexID) : SV_Position {
    float2 uv = float2((id << 1) & 2, id & 2);
    return float4(uv * float2(2,-2) + float2(-1,1), 0, 1);
}
float4 backPs(float4 pos : SV_Position) : SV_Target {
    float2 size = float2(backEdge.w, backCenter.w);
    float2 d = (pos.xy / size - float2(.5,.42)) * float2(size.x / size.y, 1);
    float t = saturate(length(d) / .95);
    return float4(lerp(backCenter.rgb, backEdge.rgb, t * t * (3 - 2 * t)), 1);
}
)";

struct Vertex { float position[3], normal[3], uv[2]; };
struct Constants { float clip[16], rotation[16], tint[4], material[4], backCenter[4], backEdge[4]; };

class Renderer {
public:
    QImage render(const GlbMesh& mesh, const GlbRenderOptions& options);
private:
    bool initialize();
    bool resize(QSize size);
    bool upload(const GlbMesh& mesh);
    ComPtr<ID3D11ShaderResourceView> texture(const QImage& image);
    template<typename T> ComPtr<ID3D11Buffer> buffer(const std::vector<T>& data, UINT binding) {
        ComPtr<ID3D11Buffer> buffer;
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = UINT(data.size() * sizeof(T));
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = binding;
        D3D11_SUBRESOURCE_DATA source{data.data(), 0, 0};
        device->CreateBuffer(&desc, &source, &buffer);
        return buffer;
    }

    bool attempted{false}, ready{false};
    QSize size;
    const GlbMesh* lastMesh{};
    quint64 meshIdentity{};
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11VertexShader> vertexShader;
    ComPtr<ID3D11PixelShader> pixelShader, backPixelShader;
    ComPtr<ID3D11VertexShader> backVertexShader;
    ComPtr<ID3D11InputLayout> inputLayout;
    ComPtr<ID3D11RasterizerState> solidRaster, wireRaster;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11Buffer> constants, vertices, indices;
    ComPtr<ID3D11Texture2D> target, resolved, staging;
    UINT samples{1};
    ComPtr<ID3D11RenderTargetView> targetView;
    ComPtr<ID3D11DepthStencilView> depthView;
    ComPtr<ID3D11ShaderResourceView> whiteTexture;
    std::vector<ComPtr<ID3D11ShaderResourceView>> materialTextures, surfaceTextures;
};

bool Renderer::initialize() {
    if (attempted) return ready;
    attempted = true;
    const auto create = [this](D3D_DRIVER_TYPE type) {
        return D3D11CreateDevice(nullptr,type,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
                                 device.ReleaseAndGetAddressOf(),nullptr,context.ReleaseAndGetAddressOf());
    };
    if (FAILED(create(D3D_DRIVER_TYPE_HARDWARE)) && FAILED(create(D3D_DRIVER_TYPE_WARP))) return false;
    ComPtr<ID3DBlob> vs, ps, backVs, backPs;
    const auto compile = [](const char* entry, const char* profile, ComPtr<ID3DBlob>& blob) {
        return SUCCEEDED(D3DCompile(shaders, sizeof(shaders)-1, nullptr, nullptr, nullptr, entry, profile,
                                    D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, nullptr));
    };
    if (!compile("vs", "vs_4_0", vs) || !compile("ps", "ps_4_0", ps) ||
        !compile("backVs", "vs_4_0", backVs) || !compile("backPs", "ps_4_0", backPs)) return false;
    if (FAILED(device->CreateVertexShader(backVs->GetBufferPointer(), backVs->GetBufferSize(), nullptr, &backVertexShader)) ||
        FAILED(device->CreatePixelShader(backPs->GetBufferPointer(), backPs->GetBufferSize(), nullptr, &backPixelShader))) return false;
    const D3D11_INPUT_ELEMENT_DESC inputs[]{
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0}
    };
    if (FAILED(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vertexShader)) ||
        FAILED(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &pixelShader)) ||
        FAILED(device->CreateInputLayout(inputs, 3, vs->GetBufferPointer(), vs->GetBufferSize(), &inputLayout))) return false;
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof(Constants);
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    raster.FrontCounterClockwise = TRUE;
    if (FAILED(device->CreateBuffer(&desc, nullptr, &constants)) ||
        FAILED(device->CreateRasterizerState(&raster, &solidRaster))) return false;
    raster.FillMode = D3D11_FILL_WIREFRAME;
    if (FAILED(device->CreateRasterizerState(&raster, &wireRaster))) return false;
    D3D11_SAMPLER_DESC sample{};
    sample.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sample.AddressU = sample.AddressV = sample.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sample.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device->CreateSamplerState(&sample, &sampler))) return false;
    QImage white(1, 1, QImage::Format_RGBA8888);
    white.fill(Qt::white);
    whiteTexture = texture(white);
    ready = bool(whiteTexture);
    return ready;
}

bool Renderer::resize(QSize wanted) {
    if (size == wanted) return true;
    size = {};
    target.Reset(); resolved.Reset(); staging.Reset(); targetView.Reset(); depthView.Reset();
    // 4x MSAA smooths silhouettes; the frame is resolved before it is read back.
    UINT quality = 0;
    samples = SUCCEEDED(device->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8B8A8_UNORM, 4, &quality)) &&
              quality > 0 ? 4 : 1;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = UINT(wanted.width()); desc.Height = UINT(wanted.height());
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &staging))) return false;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.CPUAccessFlags = 0;
    if (samples > 1 && FAILED(device->CreateTexture2D(&desc, nullptr, &resolved))) return false;
    desc.SampleDesc.Count = samples;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &target)) ||
        FAILED(device->CreateRenderTargetView(target.Get(), nullptr, &targetView))) return false;
    desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    desc.CPUAccessFlags = 0;
    ComPtr<ID3D11Texture2D> depth;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &depth)) ||
        FAILED(device->CreateDepthStencilView(depth.Get(), nullptr, &depthView))) return false;
    size = wanted;
    return true;
}

ComPtr<ID3D11ShaderResourceView> Renderer::texture(const QImage& image) {
    ComPtr<ID3D11ShaderResourceView> view;
    if (image.isNull()) return view;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = UINT(image.width()); desc.Height = UINT(image.height());
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    const D3D11_SUBRESOURCE_DATA pixels{image.constBits(), UINT(image.bytesPerLine()), 0};
    ComPtr<ID3D11Texture2D> surface;
    if (SUCCEEDED(device->CreateTexture2D(&desc, &pixels, &surface)))
        device->CreateShaderResourceView(surface.Get(), nullptr, &view);
    return view;
}

bool Renderer::upload(const GlbMesh& mesh) {
    if (lastMesh == &mesh && meshIdentity == mesh.identity && vertices && indices) return true;
    if (mesh.vertices.size() > std::numeric_limits<UINT>::max() / sizeof(Vertex) ||
        mesh.triangles.size() > std::numeric_limits<UINT>::max() / (3 * sizeof(quint32))) return false;
    vertices.Reset();
    indices.Reset();
    materialTextures.clear();
    surfaceTextures.clear();
    std::vector<Vertex> packed;
    packed.reserve(mesh.vertices.size());
    for (const auto& v : mesh.vertices)
        packed.push_back({{v.position.x(),v.position.y(),v.position.z()},
                          {v.normal.x(),v.normal.y(),v.normal.z()}, {v.uv.x(),v.uv.y()}});
    std::vector<quint32> triangles;
    triangles.reserve(mesh.triangles.size()*3);
    for (const auto& t : mesh.triangles)
        triangles.insert(triangles.end(), {t.i0,t.i1,t.i2});
    vertices = buffer(packed, D3D11_BIND_VERTEX_BUFFER);
    indices = buffer(triangles, D3D11_BIND_INDEX_BUFFER);
    for (const auto& material : mesh.materials) {
        materialTextures.push_back(texture(material.baseTexture));
        surfaceTextures.push_back(texture(material.metallicRoughnessTexture));
    }
    lastMesh = &mesh;
    meshIdentity = mesh.identity;
    return vertices && indices;
}

QImage Renderer::render(const GlbMesh& mesh, const GlbRenderOptions& options) {
    if (mesh.vertices.empty() || mesh.triangles.empty() || !initialize() ||
        !resize(frameSize(options)) || !upload(mesh)) return {};
    const Projection camera(size,options);
    const float clear[]{float(options.backgroundColor.redF()),float(options.backgroundColor.greenF()),
                        float(options.backgroundColor.blueF()),1.f};
    context->ClearRenderTargetView(targetView.Get(),clear);
    context->ClearDepthStencilView(depthView.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
    const D3D11_VIEWPORT viewport{0,0,float(size.width()),float(size.height()),0,1};
    context->RSSetViewports(1,&viewport);
    Constants values{};
    // Background: soft radial gradient derived from the chosen color, lighter behind the model.
    const auto& bg = options.backgroundColor;
    const auto channel = [](float c, float scale, float lift) { return std::clamp(c * scale + lift, 0.f, 1.f); };
    const float bgRgb[]{float(bg.redF()), float(bg.greenF()), float(bg.blueF())};
    for (int i = 0; i < 3; ++i) {
        values.backCenter[i] = channel(bgRgb[i], 1.22f, .035f);
        values.backEdge[i] = channel(bgRgb[i], .68f, 0.f);
    }
    values.backEdge[3] = float(size.width());
    values.backCenter[3] = float(size.height());
    context->UpdateSubresource(constants.Get(),0,nullptr,&values,0,0);
    context->OMSetRenderTargets(1, targetView.GetAddressOf(), nullptr);
    context->RSSetState(solidRaster.Get());
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(backVertexShader.Get(),nullptr,0);
    context->PSSetShader(backPixelShader.Get(),nullptr,0);
    context->PSSetConstantBuffers(0,1,constants.GetAddressOf());
    context->Draw(3,0);
    context->OMSetRenderTargets(1, targetView.GetAddressOf(), depthView.Get());
    context->RSSetState(options.wireframe ? wireRaster.Get() : solidRaster.Get());
    const UINT stride = sizeof(Vertex), offset = 0;
    context->IASetVertexBuffers(0,1,vertices.GetAddressOf(),&stride,&offset);
    context->IASetIndexBuffer(indices.Get(),DXGI_FORMAT_R32_UINT,0);
    context->IASetInputLayout(inputLayout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vertexShader.Get(),nullptr,0);
    context->PSSetShader(pixelShader.Get(),nullptr,0);
    context->VSSetConstantBuffers(0,1,constants.GetAddressOf());
    context->PSSetConstantBuffers(0,1,constants.GetAddressOf());
    context->PSSetSamplers(0,1,sampler.GetAddressOf());
    std::memcpy(values.clip,camera.clip.constData(),sizeof(values.clip));
    std::memcpy(values.rotation,camera.rotation.constData(),sizeof(values.rotation));
    const auto draw = [&](const GlbPrimitive& range) {
        const bool hasMaterial = range.material >= 0 && size_t(range.material) < mesh.materials.size();
        const GlbMaterial material = hasMaterial ? mesh.materials[range.material] : GlbMaterial{};
        const auto color = mesh.primitives.empty() || options.wireframe ? options.meshColor : material.baseColor;
        values.tint[0]=float(color.redF()); values.tint[1]=float(color.greenF());
        values.tint[2]=float(color.blueF()); values.tint[3]=float(color.alphaF());
        values.material[0]=material.metallic; values.material[1]=material.roughness;
        values.material[2]=material.alphaCutoff; values.material[3]=options.exposure;
        auto* view = hasMaterial && !options.wireframe ? materialTextures[range.material].Get() : nullptr;
        if (!view) view = whiteTexture.Get();
        auto* surface = hasMaterial ? surfaceTextures[range.material].Get() : nullptr;
        if (!surface) surface = whiteTexture.Get();
        ID3D11ShaderResourceView* views[]{view, surface};
        context->PSSetShaderResources(0,2,views);
        context->UpdateSubresource(constants.Get(),0,nullptr,&values,0,0);
        context->DrawIndexed(UINT(range.triangleCount*3),UINT(range.firstTriangle*3),0);
    };
    if (mesh.primitives.empty()) draw({0,mesh.triangles.size(),-1});
    else for (const auto& range : mesh.primitives) draw(range);
    context->OMSetRenderTargets(0,nullptr,nullptr);
    if (resolved) {
        context->ResolveSubresource(resolved.Get(),0,target.Get(),0,DXGI_FORMAT_R8G8B8A8_UNORM);
        context->CopyResource(staging.Get(),resolved.Get());
    } else {
        context->CopyResource(staging.Get(),target.Get());
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped))) return {};
    QImage frame(size,QImage::Format_RGBA8888);
    for (int y=0; y<frame.height(); ++y)
        std::memcpy(frame.scanLine(y), static_cast<const char*>(mapped.pData)+y*mapped.RowPitch, size.width()*4);
    context->Unmap(staging.Get(),0);
    return frame;
}
}

QImage renderGpu(const Services::GlbMesh& mesh, const Services::GlbRenderOptions& options) {
    static std::mutex guard;
    static Renderer renderer;
    const std::scoped_lock lock(guard);
    return renderer.render(mesh, options);
}
}
#else
QImage ModelViewer::renderGpu(const Services::GlbMesh&, const Services::GlbRenderOptions&) { return {}; }
#endif
