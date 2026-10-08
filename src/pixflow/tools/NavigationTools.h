#pragma once

#include "ITool.h"

namespace QuickCanvas {

class HandTool : public ITool {
public:
    HandTool() = default;
    ~HandTool() override = default;

    ToolType getType() const override { return ToolType::Hand; }
    QString getName() const override { return "Hand"; }
    QString getLocalizedName() const override { return "Рука (Панорама)"; }
    QString getShortcut() const override { return "H"; }
    QCursor getCursor() const override { return Qt::OpenHandCursor; }
};

class ZoomTool : public ITool {
public:
    ZoomTool() = default;
    ~ZoomTool() override = default;

    ToolType getType() const override { return ToolType::Zoom; }
    QString getName() const override { return "Zoom"; }
    QString getLocalizedName() const override { return "Лупа (Масштаб)"; }
    QString getShortcut() const override { return "Z"; }
    QCursor getCursor() const override { return Qt::CrossCursor; }
};

} // namespace QuickCanvas
