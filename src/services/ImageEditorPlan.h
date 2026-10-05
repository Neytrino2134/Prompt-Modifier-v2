#pragma once
#include "../core/execution/ImageRequest.h"
#include "../canvas/NodeEntity.h"
#include <QMap>

namespace Services {
struct EditorInputs { QStringList imagesA, imagesB, text; QMap<int,QString> framePrompts; };
struct EditorFrame { int index; ImageRequest request; };
struct EditorPlan { QVector<EditorFrame> frames; QString error; };
class ImageEditorPlan {
public:
    static void addPromptInput(EditorInputs& inputs,const QString& text);
    static EditorPlan build(const Canvas::NodeEntity& node,EditorInputs inputs,const QString& document);
};
}
