#include "NodePainters.h"
#include "canvas/ImageEditorLayout.h"
#include "services/ModelCatalog.h"
#include "NodePaintPrimitives.h"
#include "rendering/ToggleAnimationManager.h"
#include "canvas/EditorCanvasPaging.h"
#include "services/PreviewImageCache.h"
#include <QPainterPath>
#include <QFile>

#include "ImageEditorPaintSupport.h"

namespace Rendering::Nodes {

void paintImageEditor(const NodePaintContext &context) {
    const ImageEditorPaintContext state(context);
    paintEditorInputPanel(state);
    paintEditorOutputToolbar(state);
    paintEditorGenerationControls(state);
    paintEditorOutputGallery(state);
}

} // namespace Rendering::Nodes
