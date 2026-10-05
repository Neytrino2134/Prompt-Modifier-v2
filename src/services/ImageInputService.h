#pragma once
#include "../canvas/NodeEntity.h"
#include "FrameExport.h"
namespace Services {
struct ImageInputResult {QVector<ExportFrame> frames;QString error;};
// Local transforms share one implementation for graph, ZIP and Note. Originals are never previews.
class ImageInputService {
public:
    static ImageInputResult prepare(const Canvas::NodeEntity& node,const QString& assetRoot);
};
}
