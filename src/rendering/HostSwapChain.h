#pragma once
#include "D3D11Device.h"

namespace Rendering {
// An extra swap chain on the canvas device, for a node shown in its own window.
class HostSwapChain {
  public:
    bool ensure(D3D11Device &device, HWND hwnd, uint32_t width, uint32_t height);
    // Binds the back buffer with the canvas device's standard states and clears it.
    void begin(D3D11Device &device, const float clearColor[4]);
    void present();
    void reset();

  private:
    ComPtr<IDXGISwapChain1> m_swapChain;
    ComPtr<ID3D11RenderTargetView> m_target;
    HWND m_hwnd{nullptr};
    uint32_t m_width{0}, m_height{0};
};
} // namespace Rendering
