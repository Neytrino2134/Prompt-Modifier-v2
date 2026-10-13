#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "canvas/ImageInputLayout.h"
#include "rendering/ToggleAnimationManager.h"
#include <QPainterPath>
#include <QFile>
#include "services/PreviewImageCache.h"

#include "ImageInputPaintSupport.h"

namespace Rendering::Nodes {

void paintImageInput(const NodePaintContext &context) {
    const ImageInputPaintContext state(context);
    paintImageInputModes(state);
    paintImageInputPreview(state);
    paintImageInputSettings(state);
    paintImageInputOptions(state);
}

} // namespace Rendering::Nodes
