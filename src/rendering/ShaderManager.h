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
};

// Constant buffer for Grid Shader (b0)
struct GridBuffer {
    DirectX::XMFLOAT2 cameraPos;
    DirectX::XMFLOAT2 viewportSize;
    float zoom;
    float padding[3];
};

class ShaderManager {
public:
    ShaderManager();
    ~ShaderManager();

    bool initialize(ID3D11Device* device);
    void cleanup();

    ID3D11VertexShader* getQuadVS() const { return m_quadVS.Get(); }
    ID3D11PixelShader* getQuadPS() const { return m_quadPS.Get(); }
    ID3D11InputLayout* getInputLayout() const { return m_inputLayout.Get(); }

    ID3D11VertexShader* getGridVS() const { return m_gridVS.Get(); }
    ID3D11PixelShader* getGridPS() const { return m_gridPS.Get(); }

    ID3D11Buffer* getCameraConstantBuffer() const { return m_cameraBuffer.Get(); }
    ID3D11Buffer* getQuadConstantBuffer() const { return m_quadBuffer.Get(); }
    ID3D11Buffer* getGridConstantBuffer() const { return m_gridBuffer.Get(); }

    void updateCameraBuffer(ID3D11DeviceContext* context, const DirectX::XMMATRIX& viewProj);
    void updateQuadBuffer(ID3D11DeviceContext* context, const QuadBuffer& quadData);
    void updateGridBuffer(ID3D11DeviceContext* context, const GridBuffer& gridData);

private:
    bool compileShader(const std::string& source, const std::string& entryPoint, const std::string& target, ID3DBlob** blob);

    ComPtr<ID3D11VertexShader> m_quadVS;
    ComPtr<ID3D11PixelShader> m_quadPS;
    ComPtr<ID3D11InputLayout> m_inputLayout;

    ComPtr<ID3D11VertexShader> m_gridVS;
    ComPtr<ID3D11PixelShader> m_gridPS;

    ComPtr<ID3D11Buffer> m_cameraBuffer;
    ComPtr<ID3D11Buffer> m_quadBuffer;
    ComPtr<ID3D11Buffer> m_gridBuffer;

    bool m_initialized{false};
};

} // namespace Rendering
