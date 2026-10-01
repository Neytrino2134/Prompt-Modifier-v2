#include "ShaderManager.h"
#include <d3dcompiler.h>
#include <iostream>

namespace Rendering {

static const char* s_quadShaderSource = R"(
cbuffer CameraBuffer : register(b0)
{
    matrix g_ViewProjection;
};

cbuffer QuadBuffer : register(b1)
{
    float4 g_BorderColor;
    float4 g_FillColor;
    float2 g_QuadSize;
    float g_BorderWidth;
    float g_IsSelected;
};

struct VS_INPUT
{
    float2 pos : POSITION;
    float2 uv : TEXCOORD0;
};

struct PS_INPUT
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    float2 worldPos : TEXCOORD1;
};

PS_INPUT VS_Main(VS_INPUT input)
{
    PS_INPUT output;
    output.pos = mul(float4(input.pos.x, input.pos.y, 0.0f, 1.0f), g_ViewProjection);
    output.uv = input.uv;
    output.worldPos = input.pos;
    return output;
}

Texture2D g_Texture : register(t0);
SamplerState g_Sampler : register(s0);

float4 PS_Main(PS_INPUT input) : SV_TARGET
{
    float4 texColor = g_Texture.Sample(g_Sampler, input.uv);
    float4 finalColor = texColor * g_FillColor;

    // Selection border / frame calculation in pixel space
    if (g_IsSelected > 0.5f)
    {
        // UV distance from edge (in fraction of quad)
        float2 distFromEdge = min(input.uv, 1.0f - input.uv) * g_QuadSize;
        float minDist = min(distFromEdge.x, distFromEdge.y);
        
        // 3.0 pixel selection border
        float borderPx = max(2.0f, g_BorderWidth);
        if (minDist < borderPx)
        {
            float alpha = saturate((borderPx - minDist) * 1.5f);
            finalColor = lerp(finalColor, g_BorderColor, alpha);
        }
    }

    return finalColor;
}
)";

static const char* s_gridShaderSource = R"(
cbuffer GridBuffer : register(b0)
{
    float2 g_CameraPos;
    float2 g_ViewportSize;
    float g_Zoom;
    float3 g_Padding;
};

struct VS_GRID_OUTPUT
{
    float4 pos : SV_POSITION;
    float2 screenPos : TEXCOORD0;
};

VS_GRID_OUTPUT VS_Grid(uint vertexId : SV_VertexID)
{
    VS_GRID_OUTPUT output;
    // Generate full-screen triangle covering [-1, 1]
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);
    output.pos = float4(uv * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 0.0f, 1.0f);
    output.screenPos = uv * g_ViewportSize;
    return output;
}

float4 PS_Grid(VS_GRID_OUTPUT input) : SV_TARGET
{
    // Convert screen pixel to world position
    float2 worldPos = g_CameraPos + (input.screenPos - g_ViewportSize * 0.5f) / g_Zoom;

    // Grid spacing in world units
    float minorStep = 50.0f;
    float majorStep = 250.0f;

    // Dynamic grid line width in world space
    float lineWidthWorld = 1.0f / g_Zoom;

    // Minor grid
    float2 minorDist = abs(frac(worldPos / minorStep + 0.5f) - 0.5f) * minorStep;
    float minorLine = min(minorDist.x, minorDist.y);
    float minorAlpha = 1.0f - saturate(minorLine / lineWidthWorld);

    // Major grid
    float2 majorDist = abs(frac(worldPos / majorStep + 0.5f) - 0.5f) * majorStep;
    float majorLine = min(majorDist.x, majorDist.y);
    float majorAlpha = 1.0f - saturate(majorLine / lineWidthWorld);

    // Fade out minor grid if zoomed out too far
    float zoomFade = saturate((g_Zoom - 0.15f) * 4.0f);

    float4 bgColor = float4(0.13f, 0.13f, 0.15f, 1.0f);
    float4 minorColor = float4(0.18f, 0.18f, 0.21f, 1.0f);
    float4 majorColor = float4(0.24f, 0.24f, 0.28f, 1.0f);

    float4 color = bgColor;
    color = lerp(color, minorColor, minorAlpha * 0.4f * zoomFade);
    color = lerp(color, majorColor, majorAlpha * 0.7f);

    return color;
}
)";

ShaderManager::ShaderManager() = default;

ShaderManager::~ShaderManager() {
    cleanup();
}

bool ShaderManager::compileShader(const std::string& source, const std::string& entryPoint, const std::string& target, ID3DBlob** blob) {
    UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#if defined(_DEBUG)
    flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
    flags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif

    ComPtr<ID3DBlob> errorBlob;
    HRESULT hr = D3DCompile(
        source.c_str(),
        source.length(),
        nullptr,
        nullptr,
        nullptr,
        entryPoint.c_str(),
        target.c_str(),
        flags,
        0,
        blob,
        errorBlob.GetAddressOf()
    );

    if (FAILED(hr)) {
        if (errorBlob) {
            std::cerr << "Shader compile error (" << entryPoint << "): "
                      << static_cast<char*>(errorBlob->GetBufferPointer()) << std::endl;
        }
        return false;
    }
    return true;
}

bool ShaderManager::initialize(ID3D11Device* device) {
    if (!device) return false;

    // 1. Compile Quad VS
    ComPtr<ID3DBlob> vsBlob;
    if (!compileShader(s_quadShaderSource, "VS_Main", "vs_5_0", vsBlob.GetAddressOf())) {
        return false;
    }
    HRESULT hr = device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, m_quadVS.GetAddressOf());
    if (FAILED(hr)) return false;

    // 2. Input Layout for Quad
    D3D11_INPUT_ELEMENT_DESC layoutDesc[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex2D, position), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex2D, uv), D3D11_INPUT_PER_VERTEX_DATA, 0 }
    };

    hr = device->CreateInputLayout(layoutDesc, ARRAYSIZE(layoutDesc), vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), m_inputLayout.GetAddressOf());
    if (FAILED(hr)) return false;

    // 3. Compile Quad PS
    ComPtr<ID3DBlob> psBlob;
    if (!compileShader(s_quadShaderSource, "PS_Main", "ps_5_0", psBlob.GetAddressOf())) {
        return false;
    }
    hr = device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, m_quadPS.GetAddressOf());
    if (FAILED(hr)) return false;

    // 4. Compile Grid VS / PS
    ComPtr<ID3DBlob> gridVsBlob;
    if (!compileShader(s_gridShaderSource, "VS_Grid", "vs_5_0", gridVsBlob.GetAddressOf())) {
        return false;
    }
    hr = device->CreateVertexShader(gridVsBlob->GetBufferPointer(), gridVsBlob->GetBufferSize(), nullptr, m_gridVS.GetAddressOf());
    if (FAILED(hr)) return false;

    ComPtr<ID3DBlob> gridPsBlob;
    if (!compileShader(s_gridShaderSource, "PS_Grid", "ps_5_0", gridPsBlob.GetAddressOf())) {
        return false;
    }
    hr = device->CreatePixelShader(gridPsBlob->GetBufferPointer(), gridPsBlob->GetBufferSize(), nullptr, m_gridPS.GetAddressOf());
    if (FAILED(hr)) return false;

    // 5. Create Constant Buffers
    D3D11_BUFFER_DESC bd = {};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;

    bd.ByteWidth = sizeof(CameraBuffer);
    hr = device->CreateBuffer(&bd, nullptr, m_cameraBuffer.GetAddressOf());
    if (FAILED(hr)) return false;

    bd.ByteWidth = sizeof(QuadBuffer);
    hr = device->CreateBuffer(&bd, nullptr, m_quadBuffer.GetAddressOf());
    if (FAILED(hr)) return false;

    bd.ByteWidth = sizeof(GridBuffer);
    hr = device->CreateBuffer(&bd, nullptr, m_gridBuffer.GetAddressOf());
    if (FAILED(hr)) return false;

    m_initialized = true;
    return true;
}

void ShaderManager::updateCameraBuffer(ID3D11DeviceContext* context, const DirectX::XMMATRIX& viewProj) {
    if (!context || !m_cameraBuffer) return;
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(context->Map(m_cameraBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        CameraBuffer* cb = static_cast<CameraBuffer*>(mapped.pData);
        cb->viewProjection = DirectX::XMMatrixTranspose(viewProj);
        context->Unmap(m_cameraBuffer.Get(), 0);
    }
}

void ShaderManager::updateQuadBuffer(ID3D11DeviceContext* context, const QuadBuffer& quadData) {
    if (!context || !m_quadBuffer) return;
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(context->Map(m_quadBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        memcpy(mapped.pData, &quadData, sizeof(QuadBuffer));
        context->Unmap(m_quadBuffer.Get(), 0);
    }
}

void ShaderManager::updateGridBuffer(ID3D11DeviceContext* context, const GridBuffer& gridData) {
    if (!context || !m_gridBuffer) return;
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(context->Map(m_gridBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        memcpy(mapped.pData, &gridData, sizeof(GridBuffer));
        context->Unmap(m_gridBuffer.Get(), 0);
    }
}

void ShaderManager::cleanup() {
    m_cameraBuffer.Reset();
    m_quadBuffer.Reset();
    m_gridBuffer.Reset();
    m_inputLayout.Reset();
    m_quadVS.Reset();
    m_quadPS.Reset();
    m_gridVS.Reset();
    m_gridPS.Reset();
    m_initialized = false;
}

} // namespace Rendering
