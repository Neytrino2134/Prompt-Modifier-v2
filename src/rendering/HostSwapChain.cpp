#include "HostSwapChain.h"

namespace Rendering {

bool HostSwapChain::ensure(D3D11Device &device, HWND hwnd, uint32_t width, uint32_t height) {
    if (!device.isInitialized() || !hwnd || !width || !height)
        return false;
    if (m_swapChain && m_hwnd == hwnd && m_width == width && m_height == height && m_target)
        return true;
    auto *context = device.getContext();
    context->OMSetRenderTargets(0, nullptr, nullptr);
    m_target.Reset();
    if (m_swapChain && m_hwnd == hwnd) {
        if (FAILED(m_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0)))
            m_swapChain.Reset();
    } else {
        m_swapChain.Reset();
    }
    if (!m_swapChain) {
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory2> factory;
        DXGI_SWAP_CHAIN_DESC1 desc = {};
        desc.Width = width;
        desc.Height = height;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.Scaling = DXGI_SCALING_NONE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        HRESULT hr = device.getDevice()->QueryInterface(IID_PPV_ARGS(dxgi.GetAddressOf()));
        if (SUCCEEDED(hr)) hr = dxgi->GetAdapter(adapter.GetAddressOf());
        if (SUCCEEDED(hr)) hr = adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()));
        if (SUCCEEDED(hr))
            hr = factory->CreateSwapChainForHwnd(device.getDevice(), hwnd, &desc, nullptr, nullptr,
                                                 m_swapChain.GetAddressOf());
        if (FAILED(hr)) {
            m_swapChain.Reset();
            return false;
        }
    }
    ComPtr<ID3D11Texture2D> backBuffer;
    if (FAILED(m_swapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()))) ||
        FAILED(device.getDevice()->CreateRenderTargetView(backBuffer.Get(), nullptr, m_target.GetAddressOf()))) {
        reset();
        return false;
    }
    m_hwnd = hwnd;
    m_width = width;
    m_height = height;
    return true;
}

void HostSwapChain::begin(D3D11Device &device, const float clearColor[4]) {
    auto *context = device.getContext();
    ID3D11RenderTargetView *targets[] = {m_target.Get()};
    context->OMSetRenderTargets(1, targets, nullptr);
    D3D11_VIEWPORT viewport = {0.f, 0.f, float(m_width), float(m_height), 0.f, 1.f};
    context->RSSetViewports(1, &viewport);
    context->ClearRenderTargetView(m_target.Get(), clearColor);
    const float blendFactor[4] = {0.f, 0.f, 0.f, 0.f};
    context->OMSetBlendState(device.getAlphaBlendState(), blendFactor, 0xffffffff);
    context->RSSetState(device.getRasterizerState());
    auto *sampler = device.getLinearSampler();
    context->PSSetSamplers(0, 1, &sampler);
}

void HostSwapChain::present() {
    // The canvas swap chain already waits for vblank; a second wait would halve its frame rate.
    if (m_swapChain)
        m_swapChain->Present(0, 0);
}

void HostSwapChain::reset() {
    m_target.Reset();
    m_swapChain.Reset();
    m_hwnd = nullptr;
    m_width = m_height = 0;
}

} // namespace Rendering
