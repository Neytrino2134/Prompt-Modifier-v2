#pragma once

#include "TextureManager.h"
#include "nodes/NodePaintContext.h"
#include "../canvas/NodeEntity.h"
#include <QImage>
#include <memory>
#include <unordered_map>

namespace Canvas {
class CanvasTextController;
}

namespace Rendering {

struct OriginalImageLayer {
    std::string textureKey;
    QRectF rect;
    QColor background;
};

class NodeUiRenderer {
public:
    NodeUiRenderer();

    // Generates / retrieves the cached GPU texture SRV for a node
    ID3D11ShaderResourceView* getNodeTexture(
        const std::shared_ptr<Canvas::NodeEntity>& node,
        TextureManager* textureManager,
        bool isSelected,
        bool isHovered,
        const Canvas::CanvasTextController* textController = nullptr
    );

    const std::vector<OriginalImageLayer>& originalImageLayers(Canvas::EntityId id) const;
    void invalidateNode(Canvas::EntityId id);
    void clearCache();
    // Only UI chrome uses a screen-sized raster during a geometry gesture.
    // Original image layers always retain their source resolution.
    void setInteractiveResize(Canvas::EntityId id, float screenScale = 1.0f);
    float rasterScale(Canvas::EntityId id) const;

    QImage renderNodeImage(
        const Canvas::NodeEntity& node,
        bool isSelected = false,
        bool isHovered = false,
        const Canvas::CanvasTextController* textController = nullptr,
        const Nodes::ImagePreviewSink* imagePreviewSink = nullptr
    );

private:
    struct NodeRenderCacheKey {
        uint64_t entityId;
        bool isSelected;
        bool isHovered;
        int width;
        int height;
        size_t contentHash;

        bool operator==(const NodeRenderCacheKey& o) const {
            return entityId == o.entityId &&
                   isSelected == o.isSelected &&
                   isHovered == o.isHovered &&
                   width == o.width &&
                   height == o.height &&
                   contentHash == o.contentHash;
        }
    };

    struct KeyHash {
        size_t operator()(const NodeRenderCacheKey& k) const noexcept {
            return std::hash<uint64_t>{}(k.entityId) ^ (std::hash<size_t>{}(k.contentHash) << 1);
        }
    };

    std::unordered_map<Canvas::EntityId,std::vector<OriginalImageLayer>> m_originalLayers;
    std::unordered_map<std::string,QString> m_originalStamps;
    std::unordered_map<Canvas::EntityId, size_t> m_nodeVersions;
    std::unordered_map<Canvas::EntityId, size_t> m_renderHashes;
    Canvas::EntityId m_resizingNodeId{0};
    float m_resizeScale{1.0f};
};

} // namespace Rendering
