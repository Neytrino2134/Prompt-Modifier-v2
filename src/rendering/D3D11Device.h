#pragma once

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <cstdint>

namespace Rendering {

using Microsoft::WRL::ComPtr;

class D3D11Device {
public:
    D3D11Device();
    ~D3D11Device();

    bool initialize(HWND hwnd, uint32_t width, uint32_t height);
    bool resize(uint32_t width, uint32_t height);
    void cleanup();

    void beginFrame(float r = 0.12f, float g = 0.12f, float b = 0.14f, float a = 1.0f);
    bool endFrame(bool vsync = true);

    ID3D11Device* getDevice() const { return m_device.Get(); }
    ID3D11DeviceContext* getContext() const { return m_context.Get(); }
    IDXGISwapChain* getSwapChain() const { return m_swapChain.Get(); }
    ID3D11RenderTargetView* getRenderTargetView() const { return m_renderTargetView.Get(); }
    ID3D11BlendState* getAlphaBlendState() const { return m_alphaBlendState.Get(); }
    ID3D11SamplerState* getLinearSampler() const { return m_linearSampler.Get(); }
    ID3D11RasterizerState* getRasterizerState() const { return m_rasterizerState.Get(); }

    uint32_t getWidth() const { return m_width; }
    uint32_t getHeight() const { return m_height; }
    bool isInitialized() const { return m_initialized; }

private:
    bool createStates();

    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_context;
    ComPtr<IDXGISwapChain> m_swapChain;
    ComPtr<ID3D11RenderTargetView> m_renderTargetView;
    ComPtr<ID3D11BlendState> m_alphaBlendState;
    ComPtr<ID3D11SamplerState> m_linearSampler;
    ComPtr<ID3D11RasterizerState> m_rasterizerState;

    HWND m_hwnd{nullptr};
    uint32_t m_width{0};
    uint32_t m_height{0};
    bool m_initialized{false};
};

} // namespace Rendering
