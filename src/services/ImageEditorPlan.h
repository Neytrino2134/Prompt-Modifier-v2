#pragma once
#include "../core/execution/ImageExecutionPlan.h"
#include "../canvas/NodeEntity.h"
#include <QMap>

namespace Services {
struct EditorInputs { QStringList imagesA, imagesB, text; QMap<int,QString> framePrompts; };
class ImageEditorPlan {
public:
    static void addPromptInput(EditorInputs& inputs,const QString& text);
    static EditorPlan build(const Canvas::NodeEntity& node,EditorInputs inputs,const QString& document);
};
}
