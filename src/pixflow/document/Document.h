#pragma once

#include <QObject>
#include <QUuid>
#include <QString>
#include <QSize>
#include <QPointF>
#include <QUndoStack>
#include <memory>
#include "../layers/LayerStack.h"
#include "../selection/SelectionMask.h"

namespace QuickCanvas {

class Document : public QObject {
    Q_OBJECT

public:
    explicit Document(const QSize& size, const QString& title = "Скриншот 1", QObject* parent = nullptr);
    Document(int width, int height, const QString& title = "Скриншот 1", QObject* parent = nullptr);
    ~Document() override = default;

    QUuid getId() const { return m_id; }
    QString getTitle() const { return m_title; }
    void setTitle(const QString& title);

    QString getFilePath() const { return m_filePath; }
    void setFilePath(const QString& path) { m_filePath = path; }

    QSize getSize() const { return m_size; }
    int getWidth() const { return m_size.width(); }
    int getHeight() const { return m_size.height(); }
    void setSize(const QSize& newSize);

    double getDpi() const { return m_dpi; }
    void setDpi(double dpi) { m_dpi = dpi; }

    bool isModified() const { return m_isModified; }
    void setModified(bool modified);

    // Layer stack access
    LayerStack& getLayerStack() { return m_layerStack; }
    const LayerStack& getLayerStack() const { return m_layerStack; }

    // Selection mask access
    SelectionMask& getSelectionMask() { return m_selectionMask; }
    const SelectionMask& getSelectionMask() const { return m_selectionMask; }

    // Undo Stack
    QUndoStack& getUndoStack() { return m_undoStack; }

    // View State (Pan / Zoom)
    double getZoom() const { return m_zoom; }
    void setZoom(double zoom);

    QPointF getPanOffset() const { return m_panOffset; }
    void setPanOffset(const QPointF& offset);

    // Rendering & Export
    QImage renderComposite() const;
    bool savePng(const QString& filePath) const;
    bool exportImage(const QString& filePath, const QString& format = "PNG", int quality = -1) const;

    // Factory methods
    static std::shared_ptr<Document> fromImage(const QImage& image, const QString& title = "Скриншот");
    static std::shared_ptr<Document> createEmpty(int width, int height, const QString& title = "Новый документ");

signals:
    void documentModified(bool isModified);
    void titleChanged(const QString& newTitle);
    void sizeChanged(const QSize& newSize);
    void zoomChanged(double newZoom);
    void panChanged(const QPointF& newPan);
    void contentChanged();

private:
    void initSelection();

    QUuid m_id;
    QString m_title;
    QString m_filePath;
    QSize m_size;
    double m_dpi{96.0};
    bool m_isModified{false};

    LayerStack m_layerStack;
    SelectionMask m_selectionMask;
    QUndoStack m_undoStack;

    double m_zoom{1.0};
    QPointF m_panOffset{0.0, 0.0};
};

} // namespace QuickCanvas
