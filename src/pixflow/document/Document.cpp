#include "Document.h"
#include <QFileInfo>

namespace QuickCanvas {

Document::Document(const QSize& size, const QString& title, QObject* parent)
    : QObject(parent), m_id(QUuid::createUuid()), m_title(title), m_size(size) {
    initSelection();
}

Document::Document(int width, int height, const QString& title, QObject* parent)
    : QObject(parent), m_id(QUuid::createUuid()), m_title(title), m_size(width, height) {
    initSelection();
}

void Document::initSelection() {
    m_selectionMask.resize(m_size);

    connect(&m_layerStack, &LayerStack::stackChanged, this, [this]() {
        setModified(true);
        emit contentChanged();
    });

    connect(&m_undoStack, &QUndoStack::indexChanged, this, [this]() {
        setModified(true);
        emit contentChanged();
    });
}

void Document::setTitle(const QString& title) {
    if (m_title != title) {
        m_title = title;
        emit titleChanged(m_title);
    }
}

void Document::setSize(const QSize& newSize) {
    if (m_size != newSize && newSize.width() > 0 && newSize.height() > 0) {
        m_size = newSize;
        m_selectionMask.resize(m_size);
        setModified(true);
        emit sizeChanged(m_size);
        emit contentChanged();
    }
}

void Document::setModified(bool modified) {
    if (m_isModified != modified) {
        m_isModified = modified;
        emit documentModified(m_isModified);
    }
}

void Document::setZoom(double zoom) {
    double clamped = std::clamp(zoom, 0.05, 32.0);
    if (std::abs(m_zoom - clamped) > 0.0001) {
        m_zoom = clamped;
        emit zoomChanged(m_zoom);
    }
}

void Document::setPanOffset(const QPointF& offset) {
    if (m_panOffset != offset) {
        m_panOffset = offset;
        emit panChanged(m_panOffset);
    }
}

QImage Document::renderComposite() const {
    return m_layerStack.renderComposite(m_size);
}

bool Document::savePng(const QString& filePath) const {
    return exportImage(filePath, "PNG", 100);
}

bool Document::exportImage(const QString& filePath, const QString& format, int quality) const {
    QImage composite = renderComposite();
    if (composite.isNull()) return false;
    return composite.save(filePath, format.toLatin1().constData(), quality);
}

std::shared_ptr<Document> Document::fromImage(const QImage& image, const QString& title) {
    if (image.isNull()) return nullptr;

    auto doc = std::make_shared<Document>(image.size(), title);
    QImage pixels = image;
    pixels.setDevicePixelRatio(1.0);
    auto bgLayer = std::make_shared<BitmapLayer>("Скриншот (фон)", pixels);
    doc->getLayerStack().addLayer(bgLayer);
    doc->setModified(false);
    return doc;
}

std::shared_ptr<Document> Document::createEmpty(int width, int height, const QString& title) {
    auto doc = std::make_shared<Document>(width, height, title);
    QImage blank(width, height, QImage::Format_ARGB32_Premultiplied);
    blank.fill(Qt::transparent);
    auto bgLayer = std::make_shared<BitmapLayer>("Фон", blank);
    doc->getLayerStack().addLayer(bgLayer);
    doc->setModified(false);
    return doc;
}

} // namespace QuickCanvas
