#pragma once

#include <memory>
#include <QImage>
#include <QColor>

namespace QuickCanvas {

class Document;
class BitmapLayer;

class SelectionOps {
public:
    // Extract selection to new layer (Ctrl+J)
    static std::shared_ptr<BitmapLayer> extractToLayer(Document& doc);

    // Cut selection to new layer (Ctrl+Shift+J)
    static std::shared_ptr<BitmapLayer> cutToLayer(Document& doc);

    // Copy operations
    static QImage copyMergedSelection(const Document& doc);
    static QImage copyMerged(const Document& doc);

    // In-place modifications
    static bool deleteSelection(Document& doc);
    static bool fillSelection(Document& doc, const QColor& color);
};

} // namespace QuickCanvas
