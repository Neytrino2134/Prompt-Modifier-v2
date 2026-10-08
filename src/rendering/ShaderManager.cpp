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
    float g_ImageZoom;
    float3 g_QuadPadding;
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
    // Node selection/hover outline: no card repaint or texture upload.
    if (g_ImageZoom < -0.5f)
    {
        float2 localPosition = (input.uv - 0.5f) * g_QuadSize;
        float2 halfSize = g_QuadSize * 0.5f - g_QuadPadding.y;
        float distance;
        if (g_ImageZoom < -1.5f)
            distance = length(localPosition) - min(halfSize.x, halfSize.y);
        else {
            float radius = min(g_QuadPadding.x, min(halfSize.x, halfSize.y));
            float2 q = abs(localPosition) - halfSize + radius;
            distance = length(max(q, 0.0f)) + min(max(q.x, q.y), 0.0f) - radius;
        }
        float aa = max(fwidth(distance) * 0.5f, 0.06f);
        float core = 1.0f - smoothstep(g_BorderWidth * 0.5f-aa, g_BorderWidth * 0.5f+aa, abs(distance));
        float glow = g_QuadPadding.z > 0.5f ? (1.0f-smoothstep(1.75f-aa,1.75f+aa,abs(distance)))*0.2745f : 0.0f;
        return float4(g_BorderColor.rgb, max(core,glow)*g_BorderColor.a);
    }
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

float4 PS_OriginalImage(PS_INPUT input) : SV_TARGET
{
    // 100/200/300% use original pixels. Zoom-out uses derivative-selected mip levels.
    float4 color = g_ImageZoom >= 1.0f
        ? g_Texture.SampleLevel(g_Sampler, input.uv, 0.0f)
        : g_Texture.Sample(g_Sampler, input.uv);
    return color * g_FillColor;
}

// Analytic circles: antialiasing follows screen pixels at every canvas zoom.
// The port pass uses BorderWidth as its hover flag (no selection border).
float4 PS_Port(PS_INPUT input) : SV_TARGET
{
    float d = length((input.uv - 0.5f) * 64.0f);
    float aa = max(fwidth(d) * 0.5f, 0.001f);
    float inner = 1.0f - smoothstep(18.5f - aa, 18.5f + aa, d);
    float3 dark = float3(15.0f, 23.0f, 42.0f) / 255.0f;
    float3 color = lerp(dark, float3(1, 1, 1), inner);
    float radius = 24.0f;
    if (g_BorderWidth > 0.5f) {
        float ring = smoothstep(24.0f - aa, 24.0f + aa, d);
        color = lerp(color, float3(1, 1, 1), ring);
        radius = 29.25f;
    }
    float coverage = 1.0f - smoothstep(radius - aa, radius + aa, d);
    return float4(color * g_FillColor.rgb, coverage * g_FillColor.a);
}

float4 PS_Wire(PS_INPUT input) : SV_TARGET
{
    // Distance from center of ribbon (0.0 at center line, 1.0 at outer boundaries)
    float edgeDist = abs(input.uv.y - 0.5f) * 2.0f;

    // Smooth anti-aliased edge falloff for buttery smooth curved lines
    float alpha = 1.0f - smoothstep(0.60f, 1.0f, edgeDist);

    float4 col = g_FillColor;
    col.a *= alpha;
    return col;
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

    // Base background color (Dark Slate Canvas)
    float4 bgColor = float4(0.045f, 0.060f, 0.098f, 1.0f);

    // 1. Dot Grid Pattern (every 40 world units)
    float dotStep = 40.0f;
    float2 dotDist = abs(frac(worldPos / dotStep + 0.5f) - 0.5f) * dotStep * g_Zoom;
    float dotLen = length(dotDist);
    float dotRadius = 1.25f;
    float dotAlpha = saturate((dotRadius - dotLen) / 0.85f);
    float4 dotColor = float4(0.25f, 0.32f, 0.42f, 1.0f);

    // Fade dots out when deeply zoomed out (<15%)
    float dotFade = saturate((g_Zoom - 0.12f) * 5.0f);
    float4 color = lerp(bgColor, dotColor, dotAlpha * 0.75f * dotFade);

    // 2. Subtle Coordinate Axis Lines (X=0, Y=0)
    float2 axisDistScreen = abs(worldPos) * g_Zoom;
    float axisLineWidth = 1.0f;
    float axisAlpha = saturate(1.0f - min(axisDistScreen.x, axisDistScreen.y) / axisLineWidth);
    float4 axisColor = float4(0.0f, 0.40f, 0.60f, 1.0f);
    color = lerp(color, axisColor, axisAlpha * 0.35f);

    // 3. Center Origin Cross at (0, 0)
    // Arm length: 9.0 screen pixels, thickness: 1.5 screen pixels, glowing bloom: 7.0 pixels
    float crossArm = 9.0f;
    float crossThick = 1.5f;
    bool inHBar = (axisDistScreen.x <= crossArm && axisDistScreen.y <= crossThick);
    bool inVBar = (axisDistScreen.y <= crossArm && axisDistScreen.x <= crossThick);

    float crossAlpha = 0.0f;
    if (inHBar || inVBar) {
        crossAlpha = 1.0f;
    } else {
        float glowDist = min(
            max(axisDistScreen.x - crossArm, axisDistScreen.y - crossThick),
            max(axisDistScreen.y - crossArm, axisDistScreen.x - crossThick)
        );
        if (glowDist < 7.0f) {
            crossAlpha = saturate((7.0f - glowDist) / 7.0f) * 0.60f;
        }
    }
    float4 crossColor = float4(0.0f, 0.85f, 1.0f, 1.0f);
    color = lerp(color, crossColor, crossAlpha);

    return color;
}
)";

static const char* s_glassShaderSource = R"(
cbuffer ScreenBuffer : register(b0)
{
    float2 g_ScreenViewportSize;
    float2 g_ScreenPadding;
};

cbuffer GlassBuffer : register(b1)
{
    float4 g_GlassTopColor;
    float4 g_GlassBottomColor;
    float4 g_GlassBorderColor;
    float2 g_GlassRectSize;
    float g_GlassCornerRadius;
    float g_GlassTopSpecular;
    float g_BlurRadius;
    float g_TimeSeconds;
    float g_ShimmerStrength;
    float g_BackdropEnabled;
    float2 g_BlurDirection;
    float2 g_BlurPadding;
};

Texture2D g_Backdrop : register(t0);
SamplerState g_BackdropSampler : register(s0);

struct VS_SCREEN_INPUT
{
    float2 pos : POSITION;
    float2 uv : TEXCOORD0;
};

struct PS_SCREEN_INPUT
{
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
    float2 pixelPos : TEXCOORD1;
};

PS_SCREEN_INPUT VS_ScreenGlass(VS_SCREEN_INPUT input)
{
    PS_SCREEN_INPUT output;
    float ndcX = (input.pos.x / g_ScreenViewportSize.x) * 2.0f - 1.0f;
    float ndcY = 1.0f - (input.pos.y / g_ScreenViewportSize.y) * 2.0f;
    output.pos = float4(ndcX, ndcY, 0.0f, 1.0f);
    output.uv = input.uv;
    output.pixelPos = input.pos;
    return output;
}

float sdRoundedBox(float2 p, float2 b, float r)
{
    float2 q = abs(p) - b + float2(r, r);
    return length(max(q, 0.0f)) + min(max(q.x, q.y), 0.0f) - r;
}

// Separable Gaussian: adjacent bilinear samples, no sparse grid of displaced copies.
float4 PS_GaussianBlur(PS_SCREEN_INPUT input) : SV_TARGET
{
    float2 uv = input.pixelPos / g_ScreenViewportSize;
    float sigma = max(g_BlurRadius / 3.0f, 0.5f);
    float3 color = 0.0f;
    float totalWeight = 0.0f;
    [unroll] for (int i = -18; i <= 18; ++i)
    {
        float offset = float(i) * g_BlurRadius / 18.0f;
        float weight = exp(-0.5f * offset * offset / (sigma * sigma));
        color += g_Backdrop.SampleLevel(g_BackdropSampler,
            uv + g_BlurDirection * offset / g_ScreenViewportSize, 0).rgb * weight;
        totalWeight += weight;
    }
    return float4(color / totalWeight, 1.0f);
}

float4 PS_ScreenGlass(PS_SCREEN_INPUT input) : SV_TARGET
{
    float2 halfSize = g_GlassRectSize * 0.5f;
    float2 p = (input.uv - 0.5f) * g_GlassRectSize;
    float dist = sdRoundedBox(p, halfSize, g_GlassCornerRadius);

    // Smooth anti-aliased edge
    float alpha = 1.0f - smoothstep(-0.8f, 0.8f, dist);
    if (alpha <= 0.001f) discard;

    // Vertical frosted glass gradient
    float4 baseColor = lerp(g_GlassTopColor, g_GlassBottomColor, input.uv.y);

    if (g_BackdropEnabled > 0.5f)
    {
        float2 uv = input.pixelPos / g_ScreenViewportSize;
        float3 blurred = g_Backdrop.Sample(g_BackdropSampler, uv).rgb;
        baseColor.rgb = lerp(blurred, baseColor.rgb, baseColor.a);
        // The sampled scene supplies transparency; output coverage only, avoiding double blending.
        baseColor.a = 1.0f;
    }
    // A single window-space light field crosses every panel and the header.
    // Panel UVs are used only for its shape and material gradient.
    float2 windowUV = input.pixelPos / g_ScreenViewportSize;
    float sweep = -0.5f + 2.0f * frac(g_TimeSeconds * 0.12f);
    float band = exp(-pow((windowUV.x + windowUV.y * 0.35f - sweep) * 5.0f, 2.0f));
    float3 iridescence = 0.5f + 0.5f * cos(float3(0.0f,2.1f,4.2f) + windowUV.x * 4.0f + g_TimeSeconds);
    baseColor.rgb += band * (0.35f + iridescence) * g_ShimmerStrength;

    // Specular top highlight edge (macOS/iOS frosted glass rim light)
    float topDist = input.uv.y * g_GlassRectSize.y;
    float topGlow = exp(-topDist * 0.35f) * g_GlassTopSpecular;
    baseColor.rgb += float3(topGlow, topGlow, topGlow);

    // Border stroke (1px inside)
    if (dist > -1.5f && g_GlassBorderColor.a > 0.0f)
    {
        float borderAlpha = smoothstep(-1.5f, 0.0f, dist);
        baseColor = lerp(baseColor, g_GlassBorderColor, borderAlpha * 0.75f);
    }

    if (g_BackdropEnabled > 0.5f) baseColor.a = 1.0f;
    baseColor.a *= alpha * (1.0f - saturate(g_BlurPadding.x));
    return baseColor;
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

    // 3. Compile Quad PS & Wire PS
    ComPtr<ID3DBlob> psBlob;
    if (!compileShader(s_quadShaderSource, "PS_Main", "ps_5_0", psBlob.GetAddressOf())) {
        return false;
    }
    hr = device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, m_quadPS.GetAddressOf());
    if (FAILED(hr)) return false;

    ComPtr<ID3DBlob> originalPsBlob;
    if (!compileShader(s_quadShaderSource,"PS_OriginalImage","ps_5_0",originalPsBlob.GetAddressOf())) return false;
    hr = device->CreatePixelShader(originalPsBlob->GetBufferPointer(),originalPsBlob->GetBufferSize(),nullptr,m_originalImagePS.GetAddressOf());
    if (FAILED(hr)) return false;

    ComPtr<ID3DBlob> portPsBlob;
    if (!compileShader(s_quadShaderSource, "PS_Port", "ps_5_0", portPsBlob.GetAddressOf())) return false;
    hr = device->CreatePixelShader(portPsBlob->GetBufferPointer(), portPsBlob->GetBufferSize(), nullptr, m_portPS.GetAddressOf());
    if (FAILED(hr)) return false;

    ComPtr<ID3DBlob> wirePsBlob;
    if (!compileShader(s_quadShaderSource, "PS_Wire", "ps_5_0", wirePsBlob.GetAddressOf())) {
        return false;
    }
    hr = device->CreatePixelShader(wirePsBlob->GetBufferPointer(), wirePsBlob->GetBufferSize(), nullptr, m_wirePS.GetAddressOf());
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

    // 5. Compile Glass VS / PS
    ComPtr<ID3DBlob> glassVsBlob;
    if (!compileShader(s_glassShaderSource, "VS_ScreenGlass", "vs_5_0", glassVsBlob.GetAddressOf())) {
        return false;
    }
    hr = device->CreateVertexShader(glassVsBlob->GetBufferPointer(), glassVsBlob->GetBufferSize(), nullptr, m_screenVS.GetAddressOf());
    if (FAILED(hr)) return false;

    ComPtr<ID3DBlob> glassPsBlob;
    if (!compileShader(s_glassShaderSource, "PS_ScreenGlass", "ps_5_0", glassPsBlob.GetAddressOf())) {
        return false;
    }
    hr = device->CreatePixelShader(glassPsBlob->GetBufferPointer(), glassPsBlob->GetBufferSize(), nullptr, m_glassPS.GetAddressOf());
    if (FAILED(hr)) return false;

    ComPtr<ID3DBlob> blurPsBlob;
    if (!compileShader(s_glassShaderSource, "PS_GaussianBlur", "ps_5_0", blurPsBlob.GetAddressOf())) return false;
    hr = device->CreatePixelShader(blurPsBlob->GetBufferPointer(), blurPsBlob->GetBufferSize(), nullptr, m_blurPS.GetAddressOf());
    if (FAILED(hr)) return false;

    // 6. Create Constant Buffers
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

    bd.ByteWidth = sizeof(ScreenBuffer);
    hr = device->CreateBuffer(&bd, nullptr, m_screenBuffer.GetAddressOf());
    if (FAILED(hr)) return false;

    bd.ByteWidth = sizeof(GlassBuffer);
    hr = device->CreateBuffer(&bd, nullptr, m_glassBuffer.GetAddressOf());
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

void ShaderManager::updateScreenBuffer(ID3D11DeviceContext* context, const ScreenBuffer& screenData) {
    if (!context || !m_screenBuffer) return;
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(context->Map(m_screenBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        memcpy(mapped.pData, &screenData, sizeof(ScreenBuffer));
        context->Unmap(m_screenBuffer.Get(), 0);
    }
}

void ShaderManager::updateGlassBuffer(ID3D11DeviceContext* context, const GlassBuffer& glassData) {
    if (!context || !m_glassBuffer) return;
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(context->Map(m_glassBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        memcpy(mapped.pData, &glassData, sizeof(GlassBuffer));
        context->Unmap(m_glassBuffer.Get(), 0);
    }
}

void ShaderManager::cleanup() {
    m_cameraBuffer.Reset();
    m_quadBuffer.Reset();
    m_gridBuffer.Reset();
    m_screenBuffer.Reset();
    m_glassBuffer.Reset();
    m_inputLayout.Reset();
    m_quadVS.Reset();
    m_quadPS.Reset();
    m_originalImagePS.Reset();
    m_wirePS.Reset();
    m_portPS.Reset();
    m_gridVS.Reset();
    m_gridPS.Reset();
    m_screenVS.Reset();
    m_glassPS.Reset();
    m_blurPS.Reset();
    m_initialized = false;
}

} // namespace Rendering
