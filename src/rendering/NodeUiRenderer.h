#pragma once

#include "TextureManager.h"
#include "nodes/NodePaintContext.h"
#include "../canvas/NodeEntity.h"
#include <QImage>
#include <QElapsedTimer>
#include <memory>
#include <unordered_map>
#include <unordered_set>

namespace Canvas {
class CanvasTextController;
}

namespace Rendering {

struct OriginalImageLayer {
    std::string textureKey;
    QRectF rect;
    QColor background;
    std::string sourcePath, sourceKey;
};

class NodeUiRenderer {
  public:
    NodeUiRenderer();

    // Generates / retrieves the cached GPU texture SRV for a node
    ID3D11ShaderResourceView *getNodeTexture(const std::shared_ptr<Canvas::NodeEntity> &node,
                                             TextureManager *textureManager, bool isSelected, bool isHovered,
                                             const Canvas::CanvasTextController *textController = nullptr);

    const std::vector<OriginalImageLayer> &originalImageLayers(Canvas::EntityId id) const;
    void invalidateNode(Canvas::EntityId id);
    void clearCache();
    // Only UI chrome uses a screen-sized raster during a geometry gesture.
    // Original image layers always retain their source resolution.
    void setInteractiveResize(Canvas::EntityId id, float screenScale = 1.0f);
    float rasterScale(Canvas::EntityId id) const;
    using PreviewRequest = std::function<void(const std::string &, const std::string &, int, bool)>;
    void setPreviewRequestHandler(PreviewRequest request) { m_requestPreview = std::move(request); }
    // Plain image entities share the preview loader: LOD textures sized to their on-screen pixels.
    void requestPreview(const std::string &path, const std::string &key, int lod) {
        if (m_requestPreview)
            m_requestPreview(path, key, lod, false);
    }
    float viewScale() const { return m_viewScale; }
    void beginFrame(float zoom, float deviceScale = 1.f) {
        Canvas::NodePresentation::zoom=zoom;
        m_frameZoom = zoom;
        m_deviceScale = deviceScale;
        m_viewScale = zoom * deviceScale;
        m_rasterBudget.start();
        m_rastersThisFrame=0;
        m_deferred = false;
    }
    // Docked and windowed nodes are drawn at 100% whatever the canvas zoom.
    void setHostedPass(bool hosted) {
        const float zoom = hosted ? 1.f : m_frameZoom;
        Canvas::NodePresentation::zoom = zoom;
        m_viewScale = zoom * m_deviceScale;
    }
    bool hasDeferredWork() const { return m_deferred; }
    // Hovered buttons with scrolling text: each frame only their area is re-rastered and uploaded
    // into the cached card texture, instead of re-rendering the whole node.
    bool hasScrollingText() const { return !m_scrollRects.empty(); }
    void markScrollRegionsDirty();

    // pixelRegion (optional, in/out): raster only this part of the card, clamped to the card size.
    QImage renderNodeImage(const Canvas::NodeEntity &node, bool isSelected = false, bool isHovered = false,
                           const Canvas::CanvasTextController *textController = nullptr,
                           const Nodes::ImagePreviewSink *imagePreviewSink = nullptr,
                           QRect *pixelRegion = nullptr);

  private:
    struct NodeRenderCacheKey {
        uint64_t entityId;
        bool isSelected;
        bool isHovered;
        int width;
        int height;
        size_t contentHash;

        bool operator==(const NodeRenderCacheKey &o) const {
            return entityId == o.entityId && isSelected == o.isSelected && isHovered == o.isHovered &&
                   width == o.width && height == o.height && contentHash == o.contentHash;
        }
    };

    struct KeyHash {
        size_t operator()(const NodeRenderCacheKey &k) const noexcept {
            return std::hash<uint64_t>{}(k.entityId) ^ (std::hash<size_t>{}(k.contentHash) << 1);
        }
    };

    std::unordered_map<Canvas::EntityId, std::vector<OriginalImageLayer>> m_originalLayers;
    std::unordered_map<std::string, QString> m_originalStamps;
    std::unordered_map<Canvas::EntityId, size_t> m_nodeVersions;
    std::unordered_map<Canvas::EntityId, size_t> m_renderHashes;
    Canvas::EntityId m_resizingNodeId{0};
    float m_resizeScale{1.0f};
    PreviewRequest m_requestPreview;
    float m_viewScale{1.f};
    float m_frameZoom{1.f};
    float m_deviceScale{1.f};
    QElapsedTimer m_rasterBudget;
    bool m_deferred = false;
    int m_rastersThisFrame=0;
    std::unordered_map<Canvas::EntityId, float> m_viewerRasterScales;
    std::unordered_map<Canvas::EntityId, QRectF> m_scrollRects; // node-local, logical units
    std::unordered_set<Canvas::EntityId> m_scrollDirty;
    void refreshPreview(OriginalImageLayer &layer, TextureManager *textures);
};

} // namespace Rendering
