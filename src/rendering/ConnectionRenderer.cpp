#include "ConnectionRenderer.h"
#include <algorithm>
#include <cmath>

namespace Rendering {

ConnectionRenderer::ConnectionRenderer() = default;

ConnectionRenderer::~ConnectionRenderer() {
    cleanup();
}

bool ConnectionRenderer::initialize(D3D11Device* device, ShaderManager* shaderManager, TextureManager* textureManager) {
    m_device = device;
    m_shaderManager = shaderManager;
    m_textureManager = textureManager;

    if (!m_device || !m_shaderManager || !m_textureManager) {
        return false;
    }

    D3D11_BUFFER_DESC bd = {};
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.ByteWidth = sizeof(Vertex2D) * MAX_CURVE_VERTICES;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    HRESULT hr = m_device->getDevice()->CreateBuffer(&bd, nullptr, m_curveVertexBuffer.GetAddressOf());
    if (FAILED(hr)) return false;

    m_initialized = true;
    return true;
}

void ConnectionRenderer::cleanup() {
    m_curveVertexBuffer.Reset();
    m_device = nullptr;
    m_shaderManager = nullptr;
    m_textureManager = nullptr;
    m_initialized = false;
}

void ConnectionRenderer::renderConnections(
    const std::unordered_map<Canvas::ConnectionId, std::shared_ptr<Canvas::ConnectionEntity>>& connections,
    const std::unordered_map<Canvas::EntityId, std::shared_ptr<Canvas::CanvasEntity>>& entities,
    const Canvas::CanvasCamera& camera,
    float viewportWidth,
    float viewportHeight
) {
    if (!m_initialized || connections.empty()) return;

    ID3D11DeviceContext* ctx = m_device->getContext();

    // Prepare pipeline for drawing curve ribbons
    UINT stride = sizeof(Vertex2D);
    UINT offset = 0;
    ID3D11Buffer* vb = m_curveVertexBuffer.Get();
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetInputLayout(m_shaderManager->getInputLayout());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

    ctx->VSSetShader(m_shaderManager->getQuadVS(), nullptr, 0);
    ctx->PSSetShader(m_shaderManager->getQuadPS(), nullptr, 0);

    ID3D11Buffer* camCb = m_shaderManager->getCameraConstantBuffer();
    ID3D11Buffer* quadCb = m_shaderManager->getQuadConstantBuffer();
    ctx->VSSetConstantBuffers(0, 1, &camCb);
    ctx->PSSetConstantBuffers(1, 1, &quadCb);

    Canvas::Rect visibleBounds = camera.getVisibleWorldBounds(viewportWidth, viewportHeight);

    for (const auto& [cid, conn] : connections) {
        auto fromIt = entities.find(conn->getFromNodeId());
        auto toIt = entities.find(conn->getToNodeId());
        if (fromIt == entities.end() || toIt == entities.end()) continue;

        auto fromNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(fromIt->second);
        auto toNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(toIt->second);
        if (!fromNode || !toNode) continue;

        Canvas::Point2D p0 = fromNode->getPortWorldPosition(conn->getFromPortId());
        Canvas::Point2D p3 = toNode->getPortWorldPosition(conn->getToPortId());

        // Simple bounding check
        Canvas::Rect connBounds{
            std::min(p0.x, p3.x) - 50.0f,
            std::min(p0.y, p3.y) - 50.0f,
            std::abs(p3.x - p0.x) + 100.0f,
            std::abs(p3.y - p0.y) + 100.0f
        };

        if (!visibleBounds.intersects(connBounds)) continue;

        DirectX::XMFLOAT4 col = conn->getColor();
        if (conn->isSelected()) {
            col = DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        }

        drawBezierRibbon(p0, p3, col, conn->isSelected() ? 4.5f : 3.0f, 32);
    }
}

void ConnectionRenderer::renderActiveWire(
    const Canvas::Point2D& startWorldPos,
    const Canvas::Point2D& endWorldPos,
    const DirectX::XMFLOAT4& color,
    const Canvas::CanvasCamera& camera,
    float viewportWidth,
    float viewportHeight
) {
    if (!m_initialized) return;

    ID3D11DeviceContext* ctx = m_device->getContext();

    UINT stride = sizeof(Vertex2D);
    UINT offset = 0;
    ID3D11Buffer* vb = m_curveVertexBuffer.Get();
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetInputLayout(m_shaderManager->getInputLayout());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

    ctx->VSSetShader(m_shaderManager->getQuadVS(), nullptr, 0);
    ctx->PSSetShader(m_shaderManager->getQuadPS(), nullptr, 0);

    ID3D11Buffer* camCb = m_shaderManager->getCameraConstantBuffer();
    ID3D11Buffer* quadCb = m_shaderManager->getQuadConstantBuffer();
    ctx->VSSetConstantBuffers(0, 1, &camCb);
    ctx->PSSetConstantBuffers(1, 1, &quadCb);

    drawBezierRibbon(startWorldPos, endWorldPos, color, 3.5f, 32);
}

void ConnectionRenderer::drawBezierRibbon(
    const Canvas::Point2D& p0,
    const Canvas::Point2D& p3,
    const DirectX::XMFLOAT4& color,
    float thickness,
    int segments
) {
    ID3D11DeviceContext* ctx = m_device->getContext();

    float dx = std::abs(p3.x - p0.x);
    float handleOffset = std::max(60.0f, dx * 0.5f);

    Canvas::Point2D p1{p0.x + handleOffset, p0.y};
    Canvas::Point2D p2{p3.x - handleOffset, p3.y};

    int numPoints = std::clamp(segments, 8, 48);
    std::vector<Canvas::Point2D> curvePoints(numPoints + 1);

    for (int i = 0; i <= numPoints; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(numPoints);
        float u = 1.0f - t;
        float tt = t * t;
        float uu = u * u;
        float uuu = uu * u;
        float ttt = tt * t;

        float x = uuu * p0.x + 3.0f * uu * t * p1.x + 3.0f * u * tt * p2.x + ttt * p3.x;
        float y = uuu * p0.y + 3.0f * uu * t * p1.y + 3.0f * u * tt * p2.y + ttt * p3.y;
        curvePoints[i] = {x, y};
    }

    // Build ribbon triangle strip
    std::vector<Vertex2D> vertices;
    vertices.reserve((numPoints + 1) * 2);
    float halfThick = thickness * 0.5f;

    for (int i = 0; i <= numPoints; ++i) {
        Canvas::Point2D dir;
        if (i == 0) {
            dir = {curvePoints[1].x - curvePoints[0].x, curvePoints[1].y - curvePoints[0].y};
        } else if (i == numPoints) {
            dir = {curvePoints[numPoints].x - curvePoints[numPoints - 1].x, curvePoints[numPoints].y - curvePoints[numPoints - 1].y};
        } else {
            dir = {curvePoints[i + 1].x - curvePoints[i - 1].x, curvePoints[i + 1].y - curvePoints[i - 1].y};
        }

        float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
        if (len < 1e-4f) len = 1.0f;
        Canvas::Point2D norm{-dir.y / len, dir.x / len};

        float px = curvePoints[i].x;
        float py = curvePoints[i].y;

        float uCoord = static_cast<float>(i) / static_cast<float>(numPoints);
        vertices.push_back({ DirectX::XMFLOAT2(px + norm.x * halfThick, py + norm.y * halfThick), DirectX::XMFLOAT2(uCoord, 0.0f) });
        vertices.push_back({ DirectX::XMFLOAT2(px - norm.x * halfThick, py - norm.y * halfThick), DirectX::XMFLOAT2(uCoord, 1.0f) });
    }

    if (vertices.size() > MAX_CURVE_VERTICES) {
        vertices.resize(MAX_CURVE_VERTICES);
    }

    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(ctx->Map(m_curveVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        memcpy(mapped.pData, vertices.data(), sizeof(Vertex2D) * vertices.size());
        ctx->Unmap(m_curveVertexBuffer.Get(), 0);
    }

    QuadBuffer qb = {};
    qb.borderColor = color;
    qb.fillColor = color;
    qb.quadSize = DirectX::XMFLOAT2(100.0f, 100.0f);
    qb.borderWidth = 0.0f;
    qb.isSelected = 0.0f;

    m_shaderManager->updateQuadBuffer(ctx, qb);

    ID3D11ShaderResourceView* whiteSrv = m_textureManager ? m_textureManager->getWhiteSRV() : nullptr;
    ctx->PSSetShaderResources(0, 1, &whiteSrv);

    ctx->Draw(static_cast<UINT>(vertices.size()), 0);
}

} // namespace Rendering
