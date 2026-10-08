#pragma once
#include "../canvas/CanvasCamera.h"
#include <QImage>
#include <QColor>
#include <vector>
namespace Rendering {
// Cached content is uploaded only when text, size or hover changes. Animation
// changes geometry/opacity on the GPU, never the QWidget backing store.
struct NotificationOverlay {
    quint64 id{};
    Canvas::Rect rect;
    QImage content;
    QColor accent;
    float opacity{1};
    float scale{1};
};
}
