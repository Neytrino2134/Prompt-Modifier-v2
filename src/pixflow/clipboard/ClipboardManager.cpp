#include "ClipboardManager.h"
#include "../selection/SelectionOps.h"
#include <QGuiApplication>
#include <QClipboard>
#include <QMimeData>
#include <QJsonDocument>

namespace QuickCanvas {

ClipboardManager& ClipboardManager::instance() {
    static ClipboardManager s_instance;
    return s_instance;
}

ClipboardManager::ClipboardManager() {
    auto clipboard = QGuiApplication::clipboard();
    if (clipboard) {
        connect(clipboard, &QClipboard::dataChanged, this, &ClipboardManager::clipboardChanged);
    }
}

void ClipboardManager::copyDocument(const Document& doc) {
    QImage composite = doc.renderComposite();
    if (!composite.isNull()) {
        copyImage(composite);
    }
}

void ClipboardManager::copySelection(const Document& doc) {
    QImage img = SelectionOps::copyMergedSelection(doc);
    if (!img.isNull()) {
        copyImage(img);
    } else {
        copyDocument(doc);
    }
}

void ClipboardManager::copyLayer(const std::shared_ptr<Layer>& layer, const QSize& canvasSize) {
    if (!layer) return;

    QImage rendered = layer->renderToImage();
    auto mimeData = new QMimeData();

    // Store custom QuickCanvas layer JSON
    QJsonObject layerJson = layer->toJson();
    layerJson["canvasW"] = canvasSize.width();
    layerJson["canvasH"] = canvasSize.height();

    QJsonDocument jsonDoc(layerJson);
    mimeData->setData(MIME_LAYERS, jsonDoc.toJson(QJsonDocument::Compact));

    // Also store standard bitmap for other Windows apps
    if (!rendered.isNull()) {
        mimeData->setImageData(rendered);
    }

    QGuiApplication::clipboard()->setMimeData(mimeData);
}

void ClipboardManager::copyImage(const QImage& image) {
    if (image.isNull()) return;
    QGuiApplication::clipboard()->setImage(image);
}

bool ClipboardManager::hasImage() const {
    const auto* mime = QGuiApplication::clipboard()->mimeData();
    return mime && (mime->hasImage() || mime->hasFormat(MIME_LAYERS));
}

QImage ClipboardManager::getImage() const {
    return QGuiApplication::clipboard()->image();
}

bool ClipboardManager::hasLayers() const {
    const auto* mime = QGuiApplication::clipboard()->mimeData();
    return mime && mime->hasFormat(MIME_LAYERS);
}

std::shared_ptr<Layer> ClipboardManager::pasteLayer() {
    const auto* mime = QGuiApplication::clipboard()->mimeData();
    if (!mime) return nullptr;

    if (mime->hasFormat(MIME_LAYERS)) {
        QByteArray data = mime->data(MIME_LAYERS);
        QJsonDocument doc = QJsonDocument::fromJson(data);
        if (doc.isObject()) {
            QJsonObject obj = doc.object();
            LayerType type = static_cast<LayerType>(obj["type"].toInt());
            std::shared_ptr<Layer> layer;
            switch (type) {
                case LayerType::Bitmap: layer = std::make_shared<BitmapLayer>(""); break;
                case LayerType::Text:   layer = std::make_shared<TextLayer>(""); break;
                case LayerType::Shape:  layer = std::make_shared<ShapeLayer>("", ShapeType::Rectangle, QRectF()); break;
                default:                layer = std::make_shared<BitmapLayer>(""); break;
            }
            if (layer && layer->fromJson(obj)) {
                return layer;
            }
        }
    }

    // Fallback: standard system clipboard image
    if (mime->hasImage()) {
        QImage img = qvariant_cast<QImage>(mime->imageData());
        if (!img.isNull()) {
            return std::make_shared<BitmapLayer>("Вставленный слой", img);
        }
    }

    return nullptr;
}

} // namespace QuickCanvas
