#include "ImageEntity.h"

namespace Canvas {

ImageEntity::ImageEntity(EntityId id, const std::string& filePath, const Rect& bounds, int originalWidth, int originalHeight)
    : CanvasEntity(id, EntityType::Image, bounds),
      m_filePath(filePath),
      m_textureKey(filePath),
      m_originalWidth(originalWidth),
      m_originalHeight(originalHeight) {
    if (originalWidth > 0 && originalHeight > 0) {
        m_aspectRatio = static_cast<float>(originalWidth) / static_cast<float>(originalHeight);
    }
}

void ImageEntity::setOriginalDimensions(int w, int h) {
    m_originalWidth = w;
    m_originalHeight = h;
    if (w > 0 && h > 0) {
        m_aspectRatio = static_cast<float>(w) / static_cast<float>(h);
    }
}

void ImageEntity::setRawPixelData(std::vector<uint8_t> data, int w, int h) {
    m_rawPixelData = std::move(data);
    setOriginalDimensions(w, h);
}

} // namespace Canvas
