#pragma once

#include "ITool.h"

namespace QuickCanvas {

class ToolManager;

class ColorPickerTool : public ITool {
public:
    explicit ColorPickerTool(ToolManager* toolManager);
    ~ColorPickerTool() override = default;

    ToolType getType() const override { return ToolType::ColorPicker; }
    QString getName() const override { return "Color Picker"; }
    QString getLocalizedName() const override { return "Пипетка"; }
    QString getShortcut() const override { return "I"; }
    QCursor getCursor() const override { return Qt::CrossCursor; }

    void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) override;
    void mouseMove(Document* doc, const QPointF& docPos, QMouseEvent* event) override;

private:
    void sampleColor(Document* doc, const QPointF& docPos);

    ToolManager* m_toolManager;
};

} // namespace QuickCanvas
