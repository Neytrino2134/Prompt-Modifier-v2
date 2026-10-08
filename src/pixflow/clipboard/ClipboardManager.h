#pragma once

#include <QObject>
#include <QImage>
#include <memory>
#include "../document/Document.h"

namespace QuickCanvas {

class ClipboardManager : public QObject {
    Q_OBJECT

public:
    static ClipboardManager& instance();

    void copyDocument(const Document& doc);
    void copySelection(const Document& doc);
    void copyLayer(const std::shared_ptr<Layer>& layer, const QSize& canvasSize);
    void copyImage(const QImage& image);

    bool hasImage() const;
    QImage getImage() const;

    bool hasLayers() const;
    std::shared_ptr<Layer> pasteLayer();

signals:
    void clipboardChanged();

private:
    ClipboardManager();
    ~ClipboardManager() override = default;

    const QString MIME_LAYERS = "application/x-quickcanvas-layers";
};

} // namespace QuickCanvas
