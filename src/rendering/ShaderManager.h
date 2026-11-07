#pragma once

#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <string>
#include <vector>

namespace Rendering {

using Microsoft::WRL::ComPtr;

struct Vertex2D {
    DirectX::XMFLOAT2 position;
    DirectX::XMFLOAT2 uv;
};

// Constant buffer bound to Vertex Shader (b0)
struct CameraBuffer {
    DirectX::XMMATRIX viewProjection;
};

// Constant buffer bound to Pixel / Vertex Shader (b1)
struct QuadBuffer {
    DirectX::XMFLOAT4 borderColor;    // r, g, b, a
    DirectX::XMFLOAT4 fillColor;      // r, g, b, a
    DirectX::XMFLOAT2 quadSize;       // width, height in world coords
    float borderWidth;                // in world or screen coords
    float isSelected;                 // 1.0 if selected, 0.0 otherwise
    float imageZoom{0};
    float padding[3]{};
};

// Constant buffer for Grid Shader (b0)
struct GridBuffer {
    DirectX::XMFLOAT2 cameraPos;
    DirectX::XMFLOAT2 viewportSize;
    float zoom;
    float padding[3];
};

// Constant buffer for Screen Space Shader (b0)
struct ScreenBuffer {
    DirectX::XMFLOAT2 viewportSize;
    DirectX::XMFLOAT2 padding;
};

// Constant buffer for Frosted Glass Shader (b1)
struct GlassBuffer {
    DirectX::XMFLOAT4 topColor;
    DirectX::XMFLOAT4 bottomColor;
    DirectX::XMFLOAT4 borderColor;
    DirectX::XMFLOAT2 rectSize;
    float cornerRadius;
    float topSpecular;
    float blurRadius;
    float timeSeconds;
    float shimmerStrength;
    float backdropEnabled;
    DirectX::XMFLOAT2 blurDirection;
    DirectX::XMFLOAT2 blurPadding;
};

class ShaderManager {
public:
    ShaderManager();
    ~ShaderManager();

    bool initialize(ID3D11Device* device);
    void cleanup();

    ID3D11VertexShader* getQuadVS() const { return m_quadVS.Get(); }
    ID3D11PixelShader* getOriginalImagePS() const { return m_originalImagePS.Get(); }
    ID3D11PixelShader* getQuadPS() const { return m_quadPS.Get(); }
    ID3D11PixelShader* getPortPS() const { return m_portPS.Get(); }
    ID3D11PixelShader* getWirePS() const { return m_wirePS.Get(); }
    ID3D11PixelShader* getCoveragePS() const { return m_coveragePS.Get(); }
    ID3D11InputLayout* getInputLayout() const { return m_inputLayout.Get(); }

    ID3D11VertexShader* getGridVS() const { return m_gridVS.Get(); }
    ID3D11PixelShader* getGridPS() const { return m_gridPS.Get(); }

    ID3D11VertexShader* getScreenVS() const { return m_screenVS.Get(); }
    ID3D11PixelShader* getBlurPS() const { return m_blurPS.Get(); }
    ID3D11PixelShader* getGlassPS() const { return m_glassPS.Get(); }

    ID3D11Buffer* getCameraConstantBuffer() const { return m_cameraBuffer.Get(); }
    ID3D11Buffer* getQuadConstantBuffer() const { return m_quadBuffer.Get(); }
    ID3D11Buffer* getGridConstantBuffer() const { return m_gridBuffer.Get(); }
    ID3D11Buffer* getScreenConstantBuffer() const { return m_screenBuffer.Get(); }
    ID3D11Buffer* getGlassConstantBuffer() const { return m_glassBuffer.Get(); }

    void updateCameraBuffer(ID3D11DeviceContext* context, const DirectX::XMMATRIX& viewProj);
    void updateQuadBuffer(ID3D11DeviceContext* context, const QuadBuffer& quadData);
    void updateGridBuffer(ID3D11DeviceContext* context, const GridBuffer& gridData);
    void updateScreenBuffer(ID3D11DeviceContext* context, const ScreenBuffer& screenData);
    void updateGlassBuffer(ID3D11DeviceContext* context, const GlassBuffer& glassData);

private:
    bool compileShader(const std::string& source, const std::string& entryPoint, const std::string& target, ID3DBlob** blob);

    ComPtr<ID3D11VertexShader> m_quadVS;
    ComPtr<ID3D11PixelShader> m_quadPS;
    ComPtr<ID3D11PixelShader> m_originalImagePS;
    ComPtr<ID3D11PixelShader> m_wirePS;
    ComPtr<ID3D11PixelShader> m_coveragePS;
    ComPtr<ID3D11PixelShader> m_portPS;
    ComPtr<ID3D11InputLayout> m_inputLayout;

    ComPtr<ID3D11VertexShader> m_gridVS;
    ComPtr<ID3D11PixelShader> m_gridPS;

    ComPtr<ID3D11VertexShader> m_screenVS;
    ComPtr<ID3D11PixelShader> m_glassPS;
    ComPtr<ID3D11PixelShader> m_blurPS;

    ComPtr<ID3D11Buffer> m_cameraBuffer;
    ComPtr<ID3D11Buffer> m_quadBuffer;
    ComPtr<ID3D11Buffer> m_gridBuffer;
    ComPtr<ID3D11Buffer> m_screenBuffer;
    ComPtr<ID3D11Buffer> m_glassBuffer;

    bool m_initialized{false};
};

} // namespace Rendering
