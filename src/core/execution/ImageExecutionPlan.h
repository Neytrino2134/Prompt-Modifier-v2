#pragma once
#include "ImageRequest.h"
#include <QVector>
namespace Services {
struct EditorFrame {int index;ImageRequest request;};
struct EditorPlan {QVector<EditorFrame> frames;QString error;};
struct FrameRunSummary {
    int total{0}, succeeded{0}, failed{0}, cancelled{0};
    QString error;
    bool success() const {return total>0 && succeeded==total;}
};
}
