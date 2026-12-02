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
    float3 light = normalize(float3(.45,.65,-1));
    float diffuse = saturate(dot(n, light));
    float4 surface = surfaceTexture.Sample(colorSampler,p.uv);
    float metallic = saturate(material.x * surface.b), roughness = saturate(material.y * surface.g);
    float specular = pow(saturate(dot(n, normalize(light + float3(0,0,-1)))), lerp(64, 5, roughness));
    specular *= lerp(1, .35, roughness);
    float3 reflectance = lerp(float3(.08,.08,.08), color.rgb, metallic);
    float3 rgb = color.rgb * lerp(1, .45, metallic) * (.29 + diffuse*.71) + specular * reflectance;
    return float4(saturate(rgb * material.w), 1);
}
)";

struct Vertex { float position[3], normal[3], uv[2]; };
struct Constants { float clip[16], rotation[16], tint[4], material[4]; };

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
    ComPtr<ID3D11PixelShader> pixelShader;
    ComPtr<ID3D11InputLayout> inputLayout;
    ComPtr<ID3D11RasterizerState> solidRaster, wireRaster;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11Buffer> constants, vertices, indices;
    ComPtr<ID3D11Texture2D> target, staging;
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
    ComPtr<ID3DBlob> vs, ps;
    if (FAILED(D3DCompile(shaders, sizeof(shaders)-1, nullptr, nullptr, nullptr, "vs", "vs_4_0",
                          D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vs, nullptr)) ||
        FAILED(D3DCompile(shaders, sizeof(shaders)-1, nullptr, nullptr, nullptr, "ps", "ps_4_0",
                          D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &ps, nullptr))) return false;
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
    target.Reset(); staging.Reset(); targetView.Reset(); depthView.Reset();
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = UINT(wanted.width()); desc.Height = UINT(wanted.height());
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &target)) ||
        FAILED(device->CreateRenderTargetView(target.Get(), nullptr, &targetView))) return false;
    desc.BindFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &staging))) return false;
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
    context->OMSetRenderTargets(1, targetView.GetAddressOf(), depthView.Get());
    const D3D11_VIEWPORT viewport{0,0,float(size.width()),float(size.height()),0,1};
    context->RSSetViewports(1,&viewport);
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
    Constants values{};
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
    context->CopyResource(staging.Get(),target.Get());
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
