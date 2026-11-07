#include "ShaderManager.h"
#include "ShaderSources.h"
#include <d3dcompiler.h>
#include <iostream>

namespace Rendering {

ShaderManager::ShaderManager() = default;

ShaderManager::~ShaderManager() { cleanup(); }

bool ShaderManager::compileShader(const std::string &source, const std::string &entryPoint,
                                  const std::string &target, ID3DBlob **blob) {
    UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#if defined(_DEBUG)
    flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
    flags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif

    ComPtr<ID3DBlob> errorBlob;
    HRESULT hr = D3DCompile(source.c_str(), source.length(), nullptr, nullptr, nullptr, entryPoint.c_str(),
                            target.c_str(), flags, 0, blob, errorBlob.GetAddressOf());

    if (FAILED(hr)) {
        if (errorBlob) {
            std::cerr << "Shader compile error (" << entryPoint
                      << "): " << static_cast<char *>(errorBlob->GetBufferPointer()) << std::endl;
        }
        return false;
    }
    return true;
}

bool ShaderManager::initialize(ID3D11Device *device) {
    if (!device)
        return false;

    // 1. Compile Quad VS
    ComPtr<ID3DBlob> vsBlob;
    if (!compileShader(Shaders::quad, "VS_Main", "vs_5_0", vsBlob.GetAddressOf())) {
        return false;
    }
    HRESULT hr = device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr,
                                            m_quadVS.GetAddressOf());
    if (FAILED(hr))
        return false;

    // 2. Input Layout for Quad
    D3D11_INPUT_ELEMENT_DESC layoutDesc[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex2D, position),
         D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex2D, uv), D3D11_INPUT_PER_VERTEX_DATA, 0}};

    hr = device->CreateInputLayout(layoutDesc, ARRAYSIZE(layoutDesc), vsBlob->GetBufferPointer(),
                                   vsBlob->GetBufferSize(), m_inputLayout.GetAddressOf());
    if (FAILED(hr))
        return false;

    // 3. Compile Quad PS & Wire PS
    ComPtr<ID3DBlob> psBlob;
    if (!compileShader(Shaders::quad, "PS_Main", "ps_5_0", psBlob.GetAddressOf())) {
        return false;
    }
    hr = device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr,
                                   m_quadPS.GetAddressOf());
    if (FAILED(hr))
        return false;

    ComPtr<ID3DBlob> originalPsBlob;
    if (!compileShader(Shaders::quad, "PS_OriginalImage", "ps_5_0", originalPsBlob.GetAddressOf()))
        return false;
    hr = device->CreatePixelShader(originalPsBlob->GetBufferPointer(), originalPsBlob->GetBufferSize(),
                                   nullptr, m_originalImagePS.GetAddressOf());
    if (FAILED(hr))
        return false;

    ComPtr<ID3DBlob> portPsBlob;
    if (!compileShader(Shaders::quad, "PS_Port", "ps_5_0", portPsBlob.GetAddressOf()))
        return false;
    hr = device->CreatePixelShader(portPsBlob->GetBufferPointer(), portPsBlob->GetBufferSize(), nullptr,
                                   m_portPS.GetAddressOf());
    if (FAILED(hr))
        return false;

    ComPtr<ID3DBlob> wirePsBlob;
    if (!compileShader(Shaders::quad, "PS_Wire", "ps_5_0", wirePsBlob.GetAddressOf())) {
        return false;
    }
    hr = device->CreatePixelShader(wirePsBlob->GetBufferPointer(), wirePsBlob->GetBufferSize(), nullptr,
                                   m_wirePS.GetAddressOf());
    if (FAILED(hr))
        return false;

    ComPtr<ID3DBlob> coveragePsBlob;
    if (!compileShader(Shaders::quad, "PS_Coverage", "ps_5_0", coveragePsBlob.GetAddressOf()))
        return false;
    hr = device->CreatePixelShader(coveragePsBlob->GetBufferPointer(), coveragePsBlob->GetBufferSize(), nullptr,
                                   m_coveragePS.GetAddressOf());
    if (FAILED(hr))
        return false;

    // 4. Compile Grid VS / PS
    ComPtr<ID3DBlob> gridVsBlob;
    if (!compileShader(Shaders::grid, "VS_Grid", "vs_5_0", gridVsBlob.GetAddressOf())) {
        return false;
    }
    hr = device->CreateVertexShader(gridVsBlob->GetBufferPointer(), gridVsBlob->GetBufferSize(), nullptr,
                                    m_gridVS.GetAddressOf());
    if (FAILED(hr))
        return false;

    ComPtr<ID3DBlob> gridPsBlob;
    if (!compileShader(Shaders::grid, "PS_Grid", "ps_5_0", gridPsBlob.GetAddressOf())) {
        return false;
    }
    hr = device->CreatePixelShader(gridPsBlob->GetBufferPointer(), gridPsBlob->GetBufferSize(), nullptr,
                                   m_gridPS.GetAddressOf());
    if (FAILED(hr))
        return false;

    // 5. Compile Glass VS / PS
    ComPtr<ID3DBlob> glassVsBlob;
    if (!compileShader(Shaders::glass, "VS_ScreenGlass", "vs_5_0", glassVsBlob.GetAddressOf())) {
        return false;
    }
    hr = device->CreateVertexShader(glassVsBlob->GetBufferPointer(), glassVsBlob->GetBufferSize(), nullptr,
                                    m_screenVS.GetAddressOf());
    if (FAILED(hr))
        return false;

    ComPtr<ID3DBlob> glassPsBlob;
    if (!compileShader(Shaders::glass, "PS_ScreenGlass", "ps_5_0", glassPsBlob.GetAddressOf())) {
        return false;
    }
    hr = device->CreatePixelShader(glassPsBlob->GetBufferPointer(), glassPsBlob->GetBufferSize(), nullptr,
                                   m_glassPS.GetAddressOf());
    if (FAILED(hr))
        return false;

    ComPtr<ID3DBlob> blurPsBlob;
    if (!compileShader(Shaders::glass, "PS_GaussianBlur", "ps_5_0", blurPsBlob.GetAddressOf()))
        return false;
    hr = device->CreatePixelShader(blurPsBlob->GetBufferPointer(), blurPsBlob->GetBufferSize(), nullptr,
                                   m_blurPS.GetAddressOf());
    if (FAILED(hr))
        return false;

    // 6. Create Constant Buffers
    D3D11_BUFFER_DESC bd = {};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;

    bd.ByteWidth = sizeof(CameraBuffer);
    hr = device->CreateBuffer(&bd, nullptr, m_cameraBuffer.GetAddressOf());
    if (FAILED(hr))
        return false;

    bd.ByteWidth = sizeof(QuadBuffer);
    hr = device->CreateBuffer(&bd, nullptr, m_quadBuffer.GetAddressOf());
    if (FAILED(hr))
        return false;

    bd.ByteWidth = sizeof(GridBuffer);
    hr = device->CreateBuffer(&bd, nullptr, m_gridBuffer.GetAddressOf());
    if (FAILED(hr))
        return false;

    bd.ByteWidth = sizeof(ScreenBuffer);
    hr = device->CreateBuffer(&bd, nullptr, m_screenBuffer.GetAddressOf());
    if (FAILED(hr))
        return false;

    bd.ByteWidth = sizeof(GlassBuffer);
    hr = device->CreateBuffer(&bd, nullptr, m_glassBuffer.GetAddressOf());
    if (FAILED(hr))
        return false;

    m_initialized = true;
    return true;
}

void ShaderManager::updateCameraBuffer(ID3D11DeviceContext *context, const DirectX::XMMATRIX &viewProj) {
    if (!context || !m_cameraBuffer)
        return;
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(context->Map(m_cameraBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        CameraBuffer *cb = static_cast<CameraBuffer *>(mapped.pData);
        cb->viewProjection = DirectX::XMMatrixTranspose(viewProj);
        context->Unmap(m_cameraBuffer.Get(), 0);
    }
}

void ShaderManager::updateQuadBuffer(ID3D11DeviceContext *context, const QuadBuffer &quadData) {
    if (!context || !m_quadBuffer)
        return;
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(context->Map(m_quadBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        memcpy(mapped.pData, &quadData, sizeof(QuadBuffer));
        context->Unmap(m_quadBuffer.Get(), 0);
    }
}

void ShaderManager::updateGridBuffer(ID3D11DeviceContext *context, const GridBuffer &gridData) {
    if (!context || !m_gridBuffer)
        return;
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(context->Map(m_gridBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        memcpy(mapped.pData, &gridData, sizeof(GridBuffer));
        context->Unmap(m_gridBuffer.Get(), 0);
    }
}

void ShaderManager::updateScreenBuffer(ID3D11DeviceContext *context, const ScreenBuffer &screenData) {
    if (!context || !m_screenBuffer)
        return;
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(context->Map(m_screenBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        memcpy(mapped.pData, &screenData, sizeof(ScreenBuffer));
        context->Unmap(m_screenBuffer.Get(), 0);
    }
}

void ShaderManager::updateGlassBuffer(ID3D11DeviceContext *context, const GlassBuffer &glassData) {
    if (!context || !m_glassBuffer)
        return;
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
    m_coveragePS.Reset();
    m_portPS.Reset();
    m_gridVS.Reset();
    m_gridPS.Reset();
    m_screenVS.Reset();
    m_glassPS.Reset();
    m_blurPS.Reset();
    m_initialized = false;
}

} // namespace Rendering
