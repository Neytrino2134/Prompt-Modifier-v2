#include "LayerStack.h"
#include <QJsonArray>
#include <algorithm>

namespace QuickCanvas {

LayerStack::LayerStack(QObject* parent) : QObject(parent) {}

std::shared_ptr<Layer> LayerStack::getLayer(int index) const {
    if (index >= 0 && index < static_cast<int>(m_layers.size())) {
        return m_layers[index];
    }
    return nullptr;
}

std::shared_ptr<Layer> LayerStack::getLayerById(const QUuid& id) const {
    for (const auto& layer : m_layers) {
        if (layer->getId() == id) return layer;
    }
    return nullptr;
}

int LayerStack::indexOf(const QUuid& id) const {
    for (size_t i = 0; i < m_layers.size(); ++i) {
        if (m_layers[i]->getId() == id) return static_cast<int>(i);
    }
    return -1;
}

int LayerStack::indexOf(const std::shared_ptr<Layer>& layer) const {
    if (!layer) return -1;
    return indexOf(layer->getId());
}

std::shared_ptr<Layer> LayerStack::getActiveLayer() const {
    return getLayer(m_activeIndex);
}

int LayerStack::getActiveIndex() const {
    return m_activeIndex;
}

void LayerStack::setActiveIndex(int index) {
    if (index < 0 || index >= static_cast<int>(m_layers.size())) {
        if (m_layers.empty()) {
            m_activeIndex = -1;
            emit activeLayerChanged(nullptr);
        }
        return;
    }
    if (m_activeIndex != index) {
        m_activeIndex = index;
        emit activeLayerChanged(m_layers[m_activeIndex]);
    }
}

void LayerStack::setActiveLayer(const std::shared_ptr<Layer>& layer) {
    int idx = indexOf(layer);
    if (idx >= 0) {
        setActiveIndex(idx);
    }
}

void LayerStack::addLayer(std::shared_ptr<Layer> layer) {
    if (!layer) return;
    int insertIdx = static_cast<int>(m_layers.size());
    m_layers.push_back(layer);
    m_activeIndex = insertIdx;
    emit layerAdded(insertIdx, layer);
    emit activeLayerChanged(layer);
    emit stackChanged();
}

void LayerStack::insertLayer(int index, std::shared_ptr<Layer> layer) {
    if (!layer) return;
    int clamped = std::clamp(index, 0, static_cast<int>(m_layers.size()));
    m_layers.insert(m_layers.begin() + clamped, layer);
    m_activeIndex = clamped;
    emit layerAdded(clamped, layer);
    emit activeLayerChanged(layer);
    emit stackChanged();
}

std::shared_ptr<Layer> LayerStack::removeLayer(int index) {
    if (index < 0 || index >= static_cast<int>(m_layers.size())) return nullptr;
    auto layer = m_layers[index];
    m_layers.erase(m_layers.begin() + index);

    if (m_layers.empty()) {
        m_activeIndex = -1;
    } else if (m_activeIndex >= static_cast<int>(m_layers.size())) {
        m_activeIndex = static_cast<int>(m_layers.size()) - 1;
    }

    emit layerRemoved(index, layer);
    emit activeLayerChanged(getActiveLayer());
    emit stackChanged();
    return layer;
}

bool LayerStack::removeLayer(const std::shared_ptr<Layer>& layer) {
    int idx = indexOf(layer);
    if (idx >= 0) {
        removeLayer(idx);
        return true;
    }
    return false;
}

bool LayerStack::moveLayer(int fromIndex, int toIndex) {
    if (fromIndex < 0 || fromIndex >= static_cast<int>(m_layers.size()) ||
        toIndex < 0 || toIndex >= static_cast<int>(m_layers.size()) ||
        fromIndex == toIndex) {
        return false;
    }

    auto layer = m_layers[fromIndex];
    m_layers.erase(m_layers.begin() + fromIndex);
    m_layers.insert(m_layers.begin() + toIndex, layer);

    m_activeIndex = toIndex;
    emit layerMoved(fromIndex, toIndex);
    emit activeLayerChanged(layer);
    emit stackChanged();
    return true;
}

std::shared_ptr<Layer> LayerStack::duplicateLayer(int index) {
    auto src = getLayer(index);
    if (!src) return nullptr;

    auto cloned = src->clone();
    cloned->setName(src->getName() + " (Копия)");
    std::shared_ptr<Layer> newLayer(std::move(cloned));
    insertLayer(index + 1, newLayer);
    return newLayer;
}

std::shared_ptr<Layer> LayerStack::mergeDown(int topIndex, const QSize& canvasSize) {
    if (topIndex <= 0 || topIndex >= static_cast<int>(m_layers.size())) {
        return nullptr;
    }

    int bottomIndex = topIndex - 1;
    auto topLayer = m_layers[topIndex];
    auto bottomLayer = m_layers[bottomIndex];

    QImage mergedImage(canvasSize, QImage::Format_ARGB32_Premultiplied);
    mergedImage.fill(Qt::transparent);

    QPainter painter(&mergedImage);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    bottomLayer->render(painter);
    topLayer->render(painter);
    painter.end();

    auto merged = std::make_shared<BitmapLayer>(bottomLayer->getName(), mergedImage);
    m_layers.erase(m_layers.begin() + topIndex);
    m_layers[bottomIndex] = merged;
    m_activeIndex = bottomIndex;

    emit stackChanged();
    emit activeLayerChanged(merged);
    return merged;
}

std::shared_ptr<BitmapLayer> LayerStack::flatten(const QSize& canvasSize) {
    QImage flattened = renderComposite(canvasSize);
    m_layers.clear();
    auto bgLayer = std::make_shared<BitmapLayer>("Фон (Сведённый)", flattened);
    m_layers.push_back(bgLayer);
    m_activeIndex = 0;

    emit stackChanged();
    emit activeLayerChanged(bgLayer);
    return bgLayer;
}

std::shared_ptr<Layer> LayerStack::findLayerAt(const QPointF& pos) const {
    // Iterate from top layer down to bottom
    for (int i = static_cast<int>(m_layers.size()) - 1; i >= 0; --i) {
        const auto& layer = m_layers[i];
        if (!layer->isVisible() || layer->isLocked()) continue;
        if (layer->getBounds().contains(pos)) {
            return layer;
        }
    }
    return nullptr;
}

void LayerStack::render(QPainter& painter, const QRectF& targetRect) const {
    Q_UNUSED(targetRect);
    for (const auto& layer : m_layers) {
        if (layer && layer->isVisible()) {
            layer->render(painter);
        }
    }
}

QImage LayerStack::renderComposite(const QSize& canvasSize) const {
    if (canvasSize.width() <= 0 || canvasSize.height() <= 0) {
        return QImage();
    }

    QImage composite(canvasSize, QImage::Format_ARGB32_Premultiplied);
    composite.fill(Qt::transparent);

    QPainter painter(&composite);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    render(painter);
    painter.end();

    return composite;
}

QJsonArray LayerStack::toJson() const {
    QJsonArray array;
    for (const auto& layer : m_layers) {
        if (layer) {
            array.append(layer->toJson());
        }
    }
    return array;
}

bool LayerStack::fromJson(const QJsonArray& jsonArray) {
    m_layers.clear();
    for (const auto& val : jsonArray) {
        QJsonObject obj = val.toObject();
        LayerType type = static_cast<LayerType>(obj["type"].toInt());
        std::shared_ptr<Layer> layer;
        switch (type) {
            case LayerType::Bitmap: layer = std::make_shared<BitmapLayer>(""); break;
            case LayerType::Text:   layer = std::make_shared<TextLayer>(""); break;
            case LayerType::Shape:  layer = std::make_shared<ShapeLayer>("", ShapeType::Rectangle, QRectF()); break;
            default:                layer = std::make_shared<BitmapLayer>(""); break;
        }
        if (layer && layer->fromJson(obj)) {
            m_layers.push_back(layer);
        }
    }
    m_activeIndex = m_layers.empty() ? -1 : static_cast<int>(m_layers.size()) - 1;
    emit stackChanged();
    return true;
}

} // namespace QuickCanvas
