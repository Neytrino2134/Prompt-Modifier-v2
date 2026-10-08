#pragma once

#include <QObject>
#include <vector>
#include <memory>
#include "Layer.h"
#include "BitmapLayer.h"
#include "TextLayer.h"
#include "ShapeLayer.h"

namespace QuickCanvas {

class LayerStack : public QObject {
    Q_OBJECT

public:
    explicit LayerStack(QObject* parent = nullptr);
    ~LayerStack() override = default;

    int getLayerCount() const { return static_cast<int>(m_layers.size()); }
    bool isEmpty() const { return m_layers.empty(); }

    std::shared_ptr<Layer> getLayer(int index) const;
    std::shared_ptr<Layer> getLayerById(const QUuid& id) const;
    int indexOf(const QUuid& id) const;
    int indexOf(const std::shared_ptr<Layer>& layer) const;

    std::shared_ptr<Layer> getActiveLayer() const;
    int getActiveIndex() const;
    void setActiveIndex(int index);
    void setActiveLayer(const std::shared_ptr<Layer>& layer);

    // Manipulation
    void addLayer(std::shared_ptr<Layer> layer);
    void insertLayer(int index, std::shared_ptr<Layer> layer);
    std::shared_ptr<Layer> removeLayer(int index);
    bool removeLayer(const std::shared_ptr<Layer>& layer);
    bool moveLayer(int fromIndex, int toIndex);

    std::shared_ptr<Layer> duplicateLayer(int index);
    std::shared_ptr<Layer> mergeDown(int topIndex, const QSize& canvasSize);
    std::shared_ptr<BitmapLayer> flatten(const QSize& canvasSize);

    // Hit testing
    std::shared_ptr<Layer> findLayerAt(const QPointF& pos) const;

    // Composite Rendering
    void render(QPainter& painter, const QRectF& targetRect = QRectF()) const;
    QImage renderComposite(const QSize& canvasSize) const;

    // Serialization
    QJsonArray toJson() const;
    bool fromJson(const QJsonArray& jsonArray);

    const std::vector<std::shared_ptr<Layer>>& getLayers() const { return m_layers; }

signals:
    void layerAdded(int index, std::shared_ptr<Layer> layer);
    void layerRemoved(int index, std::shared_ptr<Layer> layer);
    void layerMoved(int fromIndex, int toIndex);
    void activeLayerChanged(std::shared_ptr<Layer> layer);
    void stackChanged();

private:
    std::vector<std::shared_ptr<Layer>> m_layers;
    int m_activeIndex{-1};
};

} // namespace QuickCanvas
