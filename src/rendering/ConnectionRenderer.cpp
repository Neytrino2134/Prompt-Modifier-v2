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

void ConnectionRenderer::bindArrowPipeline() {
    ID3D11DeviceContext* ctx = m_device->getContext();
    UINT stride = sizeof(Vertex2D);
    UINT offset = 0;
    ID3D11Buffer* vb = m_curveVertexBuffer.Get();
    ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetInputLayout(m_shaderManager->getInputLayout());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(m_shaderManager->getQuadVS(), nullptr, 0);
    ctx->PSSetShader(m_shaderManager->getCoveragePS(), nullptr, 0);
    ID3D11Buffer* camCb = m_shaderManager->getCameraConstantBuffer();
    ID3D11Buffer* quadCb = m_shaderManager->getQuadConstantBuffer();
    ctx->VSSetConstantBuffers(0, 1, &camCb);
    ctx->PSSetConstantBuffers(1, 1, &quadCb);
    ID3D11ShaderResourceView* whiteSrv = m_textureManager ? m_textureManager->getWhiteSRV() : nullptr;
    ctx->PSSetShaderResources(0, 1, &whiteSrv);
}

void ConnectionRenderer::drawTriangles(const std::vector<Vertex2D>& triangles, const DirectX::XMFLOAT4& color) {
    if (triangles.size() < 3) return;
    ID3D11DeviceContext* ctx = m_device->getContext();
    QuadBuffer qb = {};
    qb.borderColor = color;
    qb.fillColor = color;
    qb.quadSize = DirectX::XMFLOAT2(100.0f, 100.0f);
    m_shaderManager->updateQuadBuffer(ctx, qb);
    const size_t chunk = MAX_CURVE_VERTICES / 3 * 3;
    for (size_t start = 0; start + 3 <= triangles.size(); start += chunk) {
        const size_t count = std::min(chunk, triangles.size() - start) / 3 * 3;
        D3D11_MAPPED_SUBRESOURCE mapped;
        if (FAILED(ctx->Map(m_curveVertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
        memcpy(mapped.pData, triangles.data() + start, sizeof(Vertex2D) * count);
        ctx->Unmap(m_curveVertexBuffer.Get(), 0);
        ctx->Draw(static_cast<UINT>(count), 0);
    }
}

namespace {

using P = Canvas::Point2D;

P normalized(P v) {
    const float l = std::max(1e-6f, std::hypot(v.x, v.y));
    return {v.x / l, v.y / l};
}

// Vertices carry coverage in uv.y: 1 on the solid core, 0 on the outer edge of the feather rim.
void addTri(std::vector<Vertex2D>& m, P a, float ca, P b, float cb, P c, float cc) {
    m.push_back({DirectX::XMFLOAT2(a.x, a.y), DirectX::XMFLOAT2(0, ca)});
    m.push_back({DirectX::XMFLOAT2(b.x, b.y), DirectX::XMFLOAT2(0, cb)});
    m.push_back({DirectX::XMFLOAT2(c.x, c.y), DirectX::XMFLOAT2(0, cc)});
}
void addQuad(std::vector<Vertex2D>& m, P a0, float c0, P a1, float c1, P b0, float d0, P b1, float d1) {
    addTri(m, a0, c0, a1, c1, b1, d1);
    addTri(m, a0, c0, b1, d1, b0, d0);
}

// Polyline stroke with mitred joints; each side gets a feather strip so edges are anti-aliased.
void appendStroke(std::vector<Vertex2D>& m, const std::vector<P>& pts, float half, float feather) {
    const size_t n = pts.size();
    if (n < 2) return;
    auto normalOf = [](P a, P b) { const P d = normalized({b.x - a.x, b.y - a.y}); return P{-d.y, d.x}; };
    std::vector<P> outerA, innerA, innerB, outerB;
    for (size_t i = 0; i < n; ++i) {
        P normal;
        float scale = 1.f;
        if (i == 0) normal = normalOf(pts[0], pts[1]);
        else if (i == n - 1) normal = normalOf(pts[n - 2], pts[n - 1]);
        else {
            const P n1 = normalOf(pts[i - 1], pts[i]), n2 = normalOf(pts[i], pts[i + 1]);
            const P mid{n1.x + n2.x, n1.y + n2.y};
            if (std::hypot(mid.x, mid.y) < 1e-3f) normal = n1;
            else {
                normal = normalized(mid);
                scale = std::min(4.f, 1.f / std::max(0.25f, normal.x * n1.x + normal.y * n1.y));
            }
        }
        const P& p = pts[i];
        const float o = half * scale, fo = (half + feather) * scale;
        outerA.push_back({p.x + normal.x * fo, p.y + normal.y * fo});
        innerA.push_back({p.x + normal.x * o, p.y + normal.y * o});
        innerB.push_back({p.x - normal.x * o, p.y - normal.y * o});
        outerB.push_back({p.x - normal.x * fo, p.y - normal.y * fo});
    }
    for (size_t i = 0; i + 1 < n; ++i) {
        const size_t j = i + 1;
        addQuad(m, outerA[i], 0, outerA[j], 0, innerA[i], 1, innerA[j], 1);
        addQuad(m, innerA[i], 1, innerA[j], 1, innerB[i], 1, innerB[j], 1);
        addQuad(m, innerB[i], 1, innerB[j], 1, outerB[i], 0, outerB[j], 0);
    }
}

// Convex filled outline with a feathered rim.
void appendFill(std::vector<Vertex2D>& m, const std::vector<P>& outline, float feather) {
    const size_t n = outline.size();
    if (n < 3) return;
    P c{0, 0};
    for (const auto& p : outline) { c.x += p.x / n; c.y += p.y / n; }
    std::vector<P> edgeNormal(n);
    for (size_t i = 0; i < n; ++i) {
        const P& a = outline[i];
        const P& b = outline[(i + 1) % n];
        P nrm = normalized({-(b.y - a.y), b.x - a.x});
        if (nrm.x * ((a.x + b.x) * 0.5f - c.x) + nrm.y * ((a.y + b.y) * 0.5f - c.y) < 0) nrm = {-nrm.x, -nrm.y};
        edgeNormal[i] = nrm;
    }
    std::vector<P> rim(n);
    for (size_t i = 0; i < n; ++i) {
        const P& n1 = edgeNormal[(i + n - 1) % n];
        const P& n2 = edgeNormal[i];
        const P v = normalized({n1.x + n2.x, n1.y + n2.y});
        const float s = std::min(4.f, 1.f / std::max(0.25f, v.x * n2.x + v.y * n2.y)) * feather;
        rim[i] = {outline[i].x + v.x * s, outline[i].y + v.y * s};
    }
    for (size_t i = 0; i < n; ++i) {
        const size_t j = (i + 1) % n;
        addTri(m, c, 1, outline[i], 1, outline[j], 1);
        addQuad(m, outline[i], 1, outline[j], 1, rim[i], 0, rim[j], 0);
    }
}

std::vector<P> circleOutline(P c, float r) {
    std::vector<P> pts;
    constexpr int n = 24;
    for (int i = 0; i < n; ++i) {
        const float t = 6.2831853f * float(i) / n;
        pts.push_back({c.x + std::cos(t) * r, c.y + std::sin(t) * r});
    }
    return pts;
}

// Triangle whose three corners are rounded with short quadratic arcs.
std::vector<P> roundedTriangle(const P (&v)[3], float radius) {
    std::vector<P> pts;
    for (int i = 0; i < 3; ++i) {
        const P& prev = v[(i + 2) % 3];
        const P& cur = v[i];
        const P& next = v[(i + 1) % 3];
        const float d0 = std::min(radius, Canvas::ArrowGeometry::dist(prev, cur) * 0.45f);
        const float d1 = std::min(radius, Canvas::ArrowGeometry::dist(cur, next) * 0.45f);
        const P u0 = normalized({prev.x - cur.x, prev.y - cur.y}), u1 = normalized({next.x - cur.x, next.y - cur.y});
        const P a{cur.x + u0.x * d0, cur.y + u0.y * d0}, b{cur.x + u1.x * d1, cur.y + u1.y * d1};
        constexpr int steps = 5;
        for (int k = 0; k <= steps; ++k) {
            const float t = float(k) / steps, s = 1 - t;
            pts.push_back({s * s * a.x + 2 * s * t * cur.x + t * t * b.x, s * s * a.y + 2 * s * t * cur.y + t * t * b.y});
        }
    }
    return pts;
}

// Point at the given path length back from the end; trims the path to it when `trim` is set.
P walkBack(std::vector<P>& pts, float length, bool trim) {
    float left = length;
    for (size_t i = pts.size() - 1; i > 0; --i) {
        const float seg = Canvas::ArrowGeometry::dist(pts[i - 1], pts[i]);
        if (seg >= left || i == 1) {
            const float t = seg > 0 ? std::min(1.f, left / seg) : 0.f;
            const P p{pts[i].x + (pts[i - 1].x - pts[i].x) * t, pts[i].y + (pts[i - 1].y - pts[i].y) * t};
            if (trim) { pts.resize(i + 1); pts.back() = p; }
            return p;
        }
        left -= seg;
    }
    return pts.front();
}

std::vector<P> dedupe(const std::vector<P>& input) {
    std::vector<P> pts;
    for (const auto& p : input)
        if (pts.empty() || Canvas::ArrowGeometry::dist(p, pts.back()) > 1e-3f) pts.push_back(p);
    return pts;
}

// Outline of the rounded arrowhead; it follows the direction of the last `head` of the path, so curves
// and arcs aim correctly.
std::vector<P> headOutline(const std::vector<P>& pts, float head) {
    const P tip = pts.back();
    auto probe = pts;
    const P back = walkBack(probe, head, false);
    const P dir = normalized({tip.x - back.x, tip.y - back.y});
    const P base{tip.x - dir.x * head, tip.y - dir.y * head};
    const float w = head * 0.5f;
    const P corners[3] = {tip, {base.x - dir.y * w, base.y + dir.x * w}, {base.x + dir.y * w, base.y - dir.x * w}};
    return roundedTriangle(corners, head * 0.22f);
}

// Closed outline as a ring stroke (the first point is repeated so the seam is joined).
void appendRing(std::vector<Vertex2D>& m, std::vector<P> outline, float half, float feather) {
    if (outline.size() < 3) return;
    outline.push_back(outline[0]);
    outline.push_back(outline[1]);
    appendStroke(m, outline, half, feather);
}

} // namespace

// Arrow: a stroke, a round dot at the start and a rounded-triangle head at the tip, all anti-aliased.
void ConnectionRenderer::drawArrowShape(std::vector<Canvas::Point2D> input, const DirectX::XMFLOAT4& color,
                                        float thickness, float head, float dot, float feather, float trimEnd) {
    auto pts = dedupe(input);
    if (pts.size() < 2) return;
    const P start = pts.front();
    std::vector<Vertex2D> mesh;
    if (head > 0) {
        appendFill(mesh, headOutline(pts, head), feather);
        // The line stops inside the head so it never shows past the rounded tip.
        walkBack(pts, head * 0.6f, true);
    } else if (trimEnd > 0) {
        walkBack(pts, trimEnd, true);
    }
    const float half = std::max(0.f, (thickness - feather) * 0.5f);
    appendStroke(mesh, pts, half, feather);
    if (dot > 0) appendFill(mesh, circleOutline(start, dot), feather);
    drawTriangles(mesh, color);
}

void ConnectionRenderer::renderArrows(const Canvas::CanvasScene& scene, const Canvas::CanvasCamera& camera,
                                      const std::vector<Canvas::Point2D>& preview,
                                      const std::vector<Canvas::Point2D>& scissors,
                                      const std::vector<Canvas::Point2D>& frameDraft) {
    if (!m_initialized || (scene.getAllArrows().empty() && scene.rectangles().empty() && preview.empty() &&
                           scissors.empty() && frameDraft.empty()))
        return;
    bindArrowPipeline();
    const float zoom = camera.getZoom();
    // Thin line that keeps its screen width when zoomed out; the feather is always one screen pixel.
    const float px = 1.f / std::clamp(zoom, .05f, 1.f);
    const float feather = 1.f / std::max(zoom, .05f);
    const float thickness = 2.5f * px, head = 13.f * px, dot = 3.5f * px;
    // Rectangle marks: the border only, in the arrows' line style, under the arrows themselves.
    for (const auto id : scene.rectangles()) {
        const auto entity = scene.getEntity(id);
        if (!entity || scene.isCollapsedMember(id)) continue;
        const auto mark = std::static_pointer_cast<Canvas::RectangleEntity>(entity);
        const auto& b = mark->getBounds();
        const float l = b.left(), r = b.right(), t = b.top(), bt = b.bottom();
        // Starts mid-edge so every corner gets a proper joint.
        const std::vector<Canvas::Point2D> outline{{(l + r) * .5f, t}, {r, t}, {r, bt}, {l, bt}, {l, t}, {(l + r) * .5f, t}};
        if (mark->isSelected()) {
            auto halo = mark->color;
            halo.w *= 0.3f;
            drawArrowShape(outline, halo, thickness + 6.f * px, 0.f, 0.f, feather);
        }
        drawArrowShape(outline, mark->color, thickness, 0.f, 0.f, feather);
    }
    for (const auto& [id, arrow] : scene.getAllArrows()) {
        const auto pts = scene.arrowPath(*arrow);
        if (pts.size() < 2) continue;
        if (arrow->cutTarget) {
            drawArrowShape(pts, DirectX::XMFLOAT4(0.98f, 0.75f, 0.14f, 1.0f), thickness + px, head, dot, feather);
            continue;
        }
        if (arrow->selected) {
            // Soft translucent halo along the line marks the selection; it stops at the head base.
            auto halo = arrow->color;
            halo.w *= 0.3f;
            drawArrowShape(pts, halo, thickness + 6.f * px, 0.f, 0.f, feather, head);
        }
        drawArrowShape(pts, arrow->color, thickness, head, dot, feather);
    }
    if (preview.size() >= 2)
        drawArrowShape(preview, DirectX::XMFLOAT4(0.133f, 0.827f, 0.933f, 0.85f), thickness, head, dot, feather);
    if (scissors.size() >= 2)
        drawArrowShape(scissors, DirectX::XMFLOAT4(0.98f, 0.75f, 0.14f, 0.9f), 2.f * px, 0.f, 0.f, feather);
    if (frameDraft.size() >= 2)
        drawArrowShape(frameDraft, DirectX::XMFLOAT4(0.133f, 0.827f, 0.933f, 0.9f), 1.5f * px, 0.f, 0.f, feather);
}

bool ConnectionRenderer::renderArrowHandles(const Canvas::CanvasScene& scene, const Canvas::CanvasCamera& camera) {
    if (!m_initialized) return false;
    const float zoom = camera.getZoom();
    const float px = 1.f / std::clamp(zoom, .05f, 1.f);
    const float feather = 1.f / std::max(zoom, .05f);
    const float head = 13.f * px, dot = 3.5f * px;
    bool bound = false;
    for (const auto& [id, arrow] : scene.getAllArrows()) {
        if (!arrow->selected || arrow->cutTarget) continue;
        const auto pts = dedupe(scene.arrowPath(*arrow));
        if (pts.size() < 2) continue;
        if (!bound) { bindArrowPipeline(); bound = true; }
        // The start dot and the head are repeated above the entities, each with a white outline:
        // these are the handles the Edit tool drags.
        std::vector<Vertex2D> fill, outline;
        const auto headShape = headOutline(pts, head);
        appendFill(fill, headShape, feather);
        appendFill(fill, circleOutline(pts.front(), dot + 1.f * px), feather);
        appendRing(outline, headShape, std::max(0.f, (2.f * px - feather) * .5f) + 1.f * px, feather);
        appendRing(outline, circleOutline(pts.front(), dot + 1.f * px), std::max(0.f, (2.f * px - feather) * .5f),
                   feather);
        drawTriangles(outline, DirectX::XMFLOAT4(1.f, 1.f, 1.f, 1.f));
        drawTriangles(fill, arrow->color);
    }
    return bound;
}

} // namespace Rendering
