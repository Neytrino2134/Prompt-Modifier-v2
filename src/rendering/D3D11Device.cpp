#include "debug/IdleCpuProfiler.h"
#include "D3D11Device.h"
#include <iostream>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

namespace Rendering {

D3D11Device::D3D11Device() = default;

D3D11Device::~D3D11Device() {
    cleanup();
}

bool D3D11Device::initialize(HWND hwnd, uint32_t width, uint32_t height) {
    if (m_initialized) {
        cleanup();
    }

    m_hwnd = hwnd;
    m_width = (width > 0) ? width : 800;
    m_height = (height > 0) ? height : 600;

    DXGI_SWAP_CHAIN_DESC scd = {};
    scd.BufferCount = 2;
    scd.BufferDesc.Width = m_width;
    scd.BufferDesc.Height = m_height;
    scd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    scd.BufferDesc.RefreshRate.Numerator = 0; // Windowed mode uses the monitor, no forced 60 Hz mode.
    scd.BufferDesc.RefreshRate.Denominator = 1;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = m_hwnd;
    scd.SampleDesc.Count = 1;
    scd.SampleDesc.Quality = 0;
    scd.Windowed = TRUE;
    scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    scd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;

    UINT creationFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#if defined(_DEBUG)
    creationFlags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

    D3D_FEATURE_LEVEL featureLevels[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0
    };
    D3D_FEATURE_LEVEL featureLevel;

    // Live window resize must not stretch the previous frame (the legacy desc
    // implies DXGI_SCALING_STRETCH): nodes jump and the UI echoes until the
    // next present. SCALING_NONE keeps old pixels pinned to the top-left.
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, creationFlags, featureLevels,
                                   ARRAYSIZE(featureLevels), D3D11_SDK_VERSION, m_device.GetAddressOf(),
                                   &featureLevel, m_context.GetAddressOf());
    if (SUCCEEDED(hr)) {
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory2> factory;
        ComPtr<IDXGISwapChain1> swapChain;
        DXGI_SWAP_CHAIN_DESC1 desc = {};
        desc.Width = m_width;
        desc.Height = m_height;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.Scaling = DXGI_SCALING_NONE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        desc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
        hr = m_device.As(&dxgi);
        if (SUCCEEDED(hr)) hr = dxgi->GetAdapter(adapter.GetAddressOf());
        if (SUCCEEDED(hr)) hr = adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()));
        if (SUCCEEDED(hr)) hr = factory->CreateSwapChainForHwnd(m_device.Get(), m_hwnd, &desc, nullptr, nullptr, swapChain.GetAddressOf());
        if (SUCCEEDED(hr)) hr = swapChain.As(&m_swapChain);
        if (FAILED(hr)) { m_swapChain.Reset(); m_context.Reset(); m_device.Reset(); }
    }

    if (FAILED(hr)) hr = D3D11CreateDeviceAndSwapChain(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        creationFlags,
        featureLevels,
        ARRAYSIZE(featureLevels),
        D3D11_SDK_VERSION,
        &scd,
        m_swapChain.GetAddressOf(),
        m_device.GetAddressOf(),
        &featureLevel,
        m_context.GetAddressOf()
    );

    // Fallback if FLIP_DISCARD fails on older platforms
    if (FAILED(hr)) {
        scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        hr = D3D11CreateDeviceAndSwapChain(
            nullptr,
            D3D_DRIVER_TYPE_HARDWARE,
            nullptr,
            creationFlags,
            featureLevels,
            ARRAYSIZE(featureLevels),
            D3D11_SDK_VERSION,
            &scd,
            m_swapChain.GetAddressOf(),
            m_device.GetAddressOf(),
            &featureLevel,
            m_context.GetAddressOf()
        );
    }

    if (FAILED(hr)) {
        return false;
    }

    // Keep the driver from queuing several frames of stale pointer positions.
    ComPtr<IDXGIDevice1> dxgiDevice;
    if (SUCCEEDED(m_device.As(&dxgiDevice))) dxgiDevice->SetMaximumFrameLatency(1);

    // Create BackBuffer RenderTargetView
    ComPtr<ID3D11Texture2D> backBuffer;
    hr = m_swapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()));
    if (FAILED(hr)) return false;

    hr = m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, m_renderTargetView.GetAddressOf());
    if (FAILED(hr)) return false;

    if (!createStates()) {
        return false;
    }

    m_initialized = true;
    return true;
}

bool D3D11Device::createStates() {
    // 1. Alpha Blend State
    D3D11_BLEND_DESC blendDesc = {};
    blendDesc.RenderTarget[0].BlendEnable = TRUE;
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

    HRESULT hr = m_device->CreateBlendState(&blendDesc, m_alphaBlendState.GetAddressOf());
    if (FAILED(hr)) return false;

    // 2. Sampler State (16x Anisotropic for ultra-crisp smooth texture scaling)
    D3D11_SAMPLER_DESC sampDesc = {};
    sampDesc.Filter = D3D11_FILTER_ANISOTROPIC;
    sampDesc.MaxAnisotropy = 16;
    sampDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampDesc.MinLOD = 0;
    sampDesc.MaxLOD = D3D11_FLOAT32_MAX;
    sampDesc.MipLODBias = -0.5f; // Sharpen mipmap sampling for ultra-readable text

    hr = m_device->CreateSamplerState(&sampDesc, m_linearSampler.GetAddressOf());
    if (FAILED(hr)) return false;

    // 3. Rasterizer State (No Culling, Scissor disabled)
    D3D11_RASTERIZER_DESC rastDesc = {};
    rastDesc.FillMode = D3D11_FILL_SOLID;
    rastDesc.CullMode = D3D11_CULL_NONE;
    rastDesc.FrontCounterClockwise = FALSE;
    rastDesc.DepthClipEnable = TRUE;

    hr = m_device->CreateRasterizerState(&rastDesc, m_rasterizerState.GetAddressOf());
    if (FAILED(hr)) return false;

    return true;
}

bool D3D11Device::resize(uint32_t width, uint32_t height) {
    if (!m_initialized || !m_swapChain) return false;
    if (width == 0 || height == 0) return true;

    if(width==m_width && height==m_height && m_renderTargetView)return true;

    // The immediate context also owns a reference to the bound back buffer.
    // Resetting only our ComPtr can leave ResizeBuffers failing during live resize.
    m_context->OMSetRenderTargets(0,nullptr,nullptr);
    m_renderTargetView.Reset();

    HRESULT hr = m_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
    const bool resized=SUCCEEDED(hr);
    if(resized) {m_width=width;m_height=height;}

    ComPtr<ID3D11Texture2D> backBuffer;
    hr = m_swapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()));
    if (FAILED(hr)) return false;

    hr = m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, m_renderTargetView.GetAddressOf());
    return resized && SUCCEEDED(hr);
}

void D3D11Device::beginFrame(float r, float g, float b, float a) {
    PM_CPU_SCOPE("D3D11Device::beginFrame");
    if (!m_initialized || !m_context || !m_renderTargetView) return;

    // Bind Render Target
    ID3D11RenderTargetView* rtvs[] = { m_renderTargetView.Get() };
    m_context->OMSetRenderTargets(1, rtvs, nullptr);

    // Set Viewport
    D3D11_VIEWPORT vp = {};
    vp.TopLeftX = 0.0f;
    vp.TopLeftY = 0.0f;
    vp.Width = static_cast<float>(m_width);
    vp.Height = static_cast<float>(m_height);
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    m_context->RSSetViewports(1, &vp);

    // Clear Color
    float clearColor[4] = { r, g, b, a };
    m_context->ClearRenderTargetView(m_renderTargetView.Get(), clearColor);

    // Set standard states
    float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    m_context->OMSetBlendState(m_alphaBlendState.Get(), blendFactor, 0xffffffff);
    m_context->RSSetState(m_rasterizerState.Get());
    m_context->PSSetSamplers(0, 1, m_linearSampler.GetAddressOf());
}

bool D3D11Device::endFrame(bool vsync) {
    PM_CPU_SCOPE("D3D11Device::endFrame");
    if (!m_initialized || !m_swapChain) return false;
    // Occluded/failed presents are not displayed frames and must not count toward FPS.
    const HRESULT result = m_swapChain->Present(vsync ? 1 : 0, 0);
    return result == S_OK;
}

void D3D11Device::cleanup() {
    m_renderTargetView.Reset();
    m_alphaBlendState.Reset();
    m_linearSampler.Reset();
    m_rasterizerState.Reset();
    m_swapChain.Reset();
    m_context.Reset();
    m_device.Reset();
    m_initialized = false;
}

} // namespace Rendering
