#include "ConnectionRenderer.h"
#include "../canvas/CanvasScene.h"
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
    ctx->PSSetShader(m_shaderManager->getWirePS(), nullptr, 0);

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
        float thick = 3.0f;
        if (conn->isHovered()) {
            col = conn->isHoverNeutral()
                      ? DirectX::XMFLOAT4(203.f / 255, 213.f / 255, 225.f / 255, 1.0f)  // Reroute tool: light grey (#cbd5e1)
                      : DirectX::XMFLOAT4(145.f / 255, 30.f / 255, 48.f / 255, 1.0f);   // Cut red (#911e30), same as the node border
            thick = 4.5f;
        } else if (conn->isSelected()) {
            col = DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
            thick = 4.5f;
        }

        thick/=std::clamp(camera.getZoom(),.05f,1.f);
        if (m_orthogonal) {
            drawOrthogonalRibbon(p0, p3, col, thick);
        } else {
            drawBezierRibbon(p0, p3, col, thick, 32);
        }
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
    ctx->PSSetShader(m_shaderManager->getWirePS(), nullptr, 0);

    ID3D11Buffer* camCb = m_shaderManager->getCameraConstantBuffer();
    ID3D11Buffer* quadCb = m_shaderManager->getQuadConstantBuffer();
    ctx->VSSetConstantBuffers(0, 1, &camCb);
    ctx->PSSetConstantBuffers(1, 1, &quadCb);

    if (m_orthogonal) {
        drawOrthogonalRibbon(startWorldPos, endWorldPos, color, 3.5f/std::clamp(camera.getZoom(),.05f,1.f));
    } else {
        drawBezierRibbon(startWorldPos, endWorldPos, color, 3.5f/std::clamp(camera.getZoom(),.05f,1.f), 32);
    }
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

    if(m_style==2) {
        p1={p0.x+(p3.x-p0.x)/3.f,p0.y+(p3.y-p0.y)/3.f};
        p2={p0.x+2.f*(p3.x-p0.x)/3.f,p0.y+2.f*(p3.y-p0.y)/3.f};
    }
    int numPoints = m_style==2?1:std::clamp(segments, 8, 48);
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

void ConnectionRenderer::drawOrthogonalRibbon(
    const Canvas::Point2D& p0,
    const Canvas::Point2D& p3,
    const DirectX::XMFLOAT4& color,
    float thickness
) {
    ID3D11DeviceContext* ctx = m_device->getContext();

    // Generate clean stepped orthogonal path points
    std::vector<Canvas::Point2D> pts;
    pts.push_back(p0);

    const float margin = 24.0f;
    if (p3.x > p0.x + margin * 2.0f) {
        // Forward flow: p0 -> midX -> p3
        float midX = (p0.x + p3.x) * 0.5f;
        pts.push_back({midX, p0.y});
        pts.push_back({midX, p3.y});
    } else {
        // Backward / close flow: step out right, step vertically, step in left
        float stepOutX = p0.x + margin;
        float stepInX = p3.x - margin;
        float midY = (p0.y + p3.y) * 0.5f;
        pts.push_back({stepOutX, p0.y});
        pts.push_back({stepOutX, midY});
        pts.push_back({stepInX, midY});
        pts.push_back({stepInX, p3.y});
    }
    pts.push_back(p3);

    // Smooth rounded 90-degree corners for circuit/stepped lines
    std::vector<Canvas::Point2D> curvePoints;
    const float cornerRadius = 6.0f;

    for (size_t i = 0; i < pts.size(); ++i) {
        if (i == 0 || i == pts.size() - 1) {
            curvePoints.push_back(pts[i]);
        } else {
            Canvas::Point2D prev = pts[i - 1];
            Canvas::Point2D curr = pts[i];
            Canvas::Point2D next = pts[i + 1];

            Canvas::Point2D v1{prev.x - curr.x, prev.y - curr.y};
            Canvas::Point2D v2{next.x - curr.x, next.y - curr.y};
            float len1 = std::sqrt(v1.x * v1.x + v1.y * v1.y);
            float len2 = std::sqrt(v2.x * v2.x + v2.y * v2.y);
            float r = std::min(cornerRadius, std::min(len1 * 0.45f, len2 * 0.45f));

            if (r > 1.0f) {
                Canvas::Point2D cp1{curr.x + (v1.x / len1) * r, curr.y + (v1.y / len1) * r};
                Canvas::Point2D cp2{curr.x + (v2.x / len2) * r, curr.y + (v2.y / len2) * r};
                curvePoints.push_back(cp1);
                for (int s = 1; s <= 3; ++s) {
                    float t = s / 4.0f;
                    float u = 1.0f - t;
                    float x = u * u * cp1.x + 2.0f * u * t * curr.x + t * t * cp2.x;
                    float y = u * u * cp1.y + 2.0f * u * t * curr.y + t * t * cp2.y;
                    curvePoints.push_back({x, y});
                }
                curvePoints.push_back(cp2);
            } else {
                curvePoints.push_back(curr);
            }
        }
    }

    // Build ribbon triangle strip
    std::vector<Vertex2D> vertices;
    vertices.reserve(curvePoints.size() * 2);
    float halfThick = thickness * 0.5f;

    size_t numPoints = curvePoints.size();
    for (size_t i = 0; i < numPoints; ++i) {
        Canvas::Point2D dir;
        if (i == 0) {
            dir = {curvePoints[1].x - curvePoints[0].x, curvePoints[1].y - curvePoints[0].y};
        } else if (i == numPoints - 1) {
            dir = {curvePoints[numPoints - 1].x - curvePoints[numPoints - 2].x, curvePoints[numPoints - 1].y - curvePoints[numPoints - 2].y};
        } else {
            dir = {curvePoints[i + 1].x - curvePoints[i - 1].x, curvePoints[i + 1].y - curvePoints[i - 1].y};
        }

        float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
        if (len < 1e-4f) len = 1.0f;
        Canvas::Point2D norm{-dir.y / len, dir.x / len};

        float px = curvePoints[i].x;
        float py = curvePoints[i].y;

        float uCoord = static_cast<float>(i) / static_cast<float>(numPoints - 1);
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

void ConnectionRenderer::bindRibbonPipeline() {
    ID3D11DeviceContext* ctx = m_device->getContext();
    UINT stride = sizeof(Vertex2D);
    UINT offset = 0;
    ID3D11Buffer* vb = m_curveVertexBuffer.Get();
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetInputLayout(m_shaderManager->getInputLayout());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->VSSetShader(m_shaderManager->getQuadVS(), nullptr, 0);
    ctx->PSSetShader(m_shaderManager->getWirePS(), nullptr, 0);
    ID3D11Buffer* camCb = m_shaderManager->getCameraConstantBuffer();
    ID3D11Buffer* quadCb = m_shaderManager->getQuadConstantBuffer();
    ctx->VSSetConstantBuffers(0, 1, &camCb);
    ctx->PSSetConstantBuffers(1, 1, &quadCb);
    ID3D11ShaderResourceView* whiteSrv = m_textureManager ? m_textureManager->getWhiteSRV() : nullptr;
    ctx->PSSetShaderResources(0, 1, &whiteSrv);
}

void ConnectionRenderer::drawStrip(const std::vector<Vertex2D>& vertices, const DirectX::XMFLOAT4& color) {
    if (vertices.size() < 3) return;
    ID3D11DeviceContext* ctx = m_device->getContext();
    const size_t count = std::min(vertices.size(), MAX_CURVE_VERTICES);
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (FAILED(ctx->Map(m_curveVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    memcpy(mapped.pData, vertices.data(), sizeof(Vertex2D) * count);
    ctx->Unmap(m_curveVertexBuffer.Get(), 0);
    QuadBuffer qb = {};
    qb.borderColor = color;
    qb.fillColor = color;
    qb.quadSize = DirectX::XMFLOAT2(100.0f, 100.0f);
    m_shaderManager->updateQuadBuffer(ctx, qb);
    ctx->Draw(static_cast<UINT>(count), 0);
}

// Polyline ribbon with mitred joints, so right-angle corners stay sharp, and a solid arrowhead at the end.
void ConnectionRenderer::drawPolyline(const std::vector<Canvas::Point2D>& input, const DirectX::XMFLOAT4& color,
                                      float thickness, float head) {
    std::vector<Canvas::Point2D> pts;
    for (const auto& p : input)
        if (pts.empty() || std::hypot(p.x - pts.back().x, p.y - pts.back().y) > 1e-3f) pts.push_back(p);
    if (pts.size() < 2) return;
    // Keep at most what fits in the vertex buffer (two vertices per point).
    while (pts.size() * 2 > MAX_CURVE_VERTICES) {
        std::vector<Canvas::Point2D> half;
        for (size_t i = 0; i < pts.size(); i += 2) half.push_back(pts[i]);
        if (half.back().x != pts.back().x || half.back().y != pts.back().y) half.push_back(pts.back());
        pts.swap(half);
    }

    Canvas::Point2D tip = pts.back(), dir{0, 0};
    if (head > 0) {
        const auto& prev = pts[pts.size() - 2];
        const float len = std::hypot(tip.x - prev.x, tip.y - prev.y);
        dir = {(tip.x - prev.x) / len, (tip.y - prev.y) / len};
        // The line stops inside the head so it does not poke through the sharp tip.
        const float cut = std::min(head * 0.7f, len * 0.9f);
        pts.back() = {tip.x - dir.x * cut, tip.y - dir.y * cut};
    }

    const float half = thickness * 0.5f;
    auto normalOf = [](Canvas::Point2D a, Canvas::Point2D b) {
        const float dx = b.x - a.x, dy = b.y - a.y, len = std::max(1e-4f, std::hypot(dx, dy));
        return Canvas::Point2D{-dy / len, dx / len};
    };
    std::vector<Vertex2D> vertices;
    const size_t n = pts.size();
    for (size_t i = 0; i < n; ++i) {
        Canvas::Point2D normal;
        float scale = 1.f;
        if (i == 0) {
            normal = normalOf(pts[0], pts[1]);
        } else if (i == n - 1) {
            normal = normalOf(pts[n - 2], pts[n - 1]);
        } else {
            const auto n1 = normalOf(pts[i - 1], pts[i]), n2 = normalOf(pts[i], pts[i + 1]);
            Canvas::Point2D m{n1.x + n2.x, n1.y + n2.y};
            const float ml = std::hypot(m.x, m.y);
            if (ml < 1e-3f) {
                normal = n1;
            } else {
                normal = {m.x / ml, m.y / ml};
                scale = std::min(4.f, 1.f / std::max(0.25f, normal.x * n1.x + normal.y * n1.y));
            }
        }
        const float u = float(i) / float(n - 1), o = half * scale;
        const auto& p = pts[i];
        vertices.push_back({DirectX::XMFLOAT2(p.x + normal.x * o, p.y + normal.y * o), DirectX::XMFLOAT2(u, 0.0f)});
        vertices.push_back({DirectX::XMFLOAT2(p.x - normal.x * o, p.y - normal.y * o), DirectX::XMFLOAT2(u, 1.0f)});
    }
    drawStrip(vertices, color);

    if (head > 0) {
        const Canvas::Point2D base{tip.x - dir.x * head, tip.y - dir.y * head};
        const float w = head * 0.42f;
        // The arrowhead is a solid triangle: uv.y 0.5 keeps the ribbon shader's edge fade off.
        drawStrip({{DirectX::XMFLOAT2(base.x - dir.y * w, base.y + dir.x * w), DirectX::XMFLOAT2(0, 0.5f)},
                   {DirectX::XMFLOAT2(base.x + dir.y * w, base.y - dir.x * w), DirectX::XMFLOAT2(0, 0.5f)},
                   {DirectX::XMFLOAT2(tip.x, tip.y), DirectX::XMFLOAT2(1, 0.5f)}},
                  color);
    }
}

void ConnectionRenderer::renderArrows(const Canvas::CanvasScene& scene, const Canvas::CanvasCamera& camera,
                                      const std::vector<Canvas::Point2D>& preview,
                                      const std::vector<Canvas::Point2D>& scissors) {
    if (!m_initialized || (scene.getAllArrows().empty() && preview.empty() && scissors.empty())) return;
    bindRibbonPipeline();
    // Thin line that keeps its screen width when zoomed out.
    const float px = 1.f / std::clamp(camera.getZoom(), .05f, 1.f);
    for (const auto& [id, arrow] : scene.getAllArrows()) {
        const auto pts = scene.arrowPath(*arrow);
        if (pts.size() < 2) continue;
        auto color = arrow->color;
        float thickness = 2.5f * px;
        if (arrow->cutTarget) {
            color = DirectX::XMFLOAT4(0.98f, 0.75f, 0.14f, 1.0f); // amber: the scissors will cut it
            thickness = 3.5f * px;
        } else if (arrow->selected) {
            color = DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
            thickness = 3.5f * px;
        }
        drawPolyline(pts, color, thickness, 14.f * px);
    }
    if (preview.size() >= 2)
        drawPolyline(preview, DirectX::XMFLOAT4(0.937f, 0.267f, 0.267f, 0.75f), 2.5f * px, 14.f * px);
    if (scissors.size() >= 2)
        drawPolyline(scissors, DirectX::XMFLOAT4(0.98f, 0.75f, 0.14f, 0.9f), 2.f * px, 0.f);
}

} // namespace Rendering
