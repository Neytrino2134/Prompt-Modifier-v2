#pragma once

#include "D3D11Device.h"
#include "ShaderManager.h"
#include "TextureManager.h"
#include "../canvas/CanvasCamera.h"
#include "../canvas/ConnectionEntity.h"
#include "../canvas/NodeEntity.h"
#include <vector>
#include <memory>

namespace Canvas { class CanvasScene; }

namespace Rendering {

class ConnectionRenderer {
public:
    ConnectionRenderer();
    ~ConnectionRenderer();

    bool initialize(D3D11Device* device, ShaderManager* shaderManager, TextureManager* textureManager);
    void cleanup();

    void renderConnections(
        const std::unordered_map<Canvas::ConnectionId, std::shared_ptr<Canvas::ConnectionEntity>>& connections,
        const std::unordered_map<Canvas::EntityId, std::shared_ptr<Canvas::CanvasEntity>>& entities,
        const Canvas::CanvasCamera& camera,
        float viewportWidth,
        float viewportHeight
    );

    void renderActiveWire(
        const Canvas::Point2D& startWorldPos,
        const Canvas::Point2D& endWorldPos,
        const DirectX::XMFLOAT4& color,
        const Canvas::CanvasCamera& camera,
        float viewportWidth,
        float viewportHeight
    );

    // Mind-map arrows of the scene, plus the arrow being drawn and the scissors stroke.
    void renderArrows(const Canvas::CanvasScene& scene, const Canvas::CanvasCamera& camera,
                      const std::vector<Canvas::Point2D>& preview, const std::vector<Canvas::Point2D>& scissors,
                      const std::vector<Canvas::Point2D>& frameDraft = {});
    // Handles of the selected arrows (ring around the start dot, outline of the head), drawn above the
    // entities; returns whether anything was drawn (the pipeline was changed).
    bool renderArrowHandles(const Canvas::CanvasScene& scene, const Canvas::CanvasCamera& camera);

    void setStyle(int style) { m_style=style; m_orthogonal=style==1; }
    void setOrthogonal(bool orthogonal) { setStyle(orthogonal?1:0); }
    bool isOrthogonal() const { return m_orthogonal; }

private:
    void drawBezierRibbon(
        const Canvas::Point2D& p0,
        const Canvas::Point2D& p3,
        const DirectX::XMFLOAT4& color,
        float thickness = 3.5f,
        int segments = 32
    );

    void drawOrthogonalRibbon(
        const Canvas::Point2D& p0,
        const Canvas::Point2D& p3,
        const DirectX::XMFLOAT4& color,
        float thickness = 3.5f
    );

    // Arrows are triangle lists drawn with the coverage shader: a solid core plus a feathered rim.
    void bindArrowPipeline();
    void drawTriangles(const std::vector<Vertex2D>& triangles, const DirectX::XMFLOAT4& color);
    // trimEnd > 0 (with head 0) stops the line that far before the tip: the selection halo skips the head.
    void drawArrowShape(std::vector<Canvas::Point2D> pts, const DirectX::XMFLOAT4& color, float thickness,
                        float head, float dot, float feather, float trimEnd = 0.f);

    D3D11Device* m_device{nullptr};
    ShaderManager* m_shaderManager{nullptr};
    TextureManager* m_textureManager{nullptr};

    ComPtr<ID3D11Buffer> m_curveVertexBuffer;
    static constexpr size_t MAX_CURVE_VERTICES = 256;
    bool m_orthogonal{true};
    int m_style{1};
    bool m_initialized{false};
};

} // namespace Rendering
