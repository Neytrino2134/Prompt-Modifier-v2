#pragma once

#include "ITool.h"
#include <QPointF>

namespace QuickCanvas {

class ToolManager;

class TextTool : public ITool {
public:
    explicit TextTool(ToolManager* toolManager);
    ~TextTool() override = default;

    ToolType getType() const override { return ToolType::Text; }
    QString getName() const override { return "Text"; }
    QString getLocalizedName() const override { return "Текст"; }
    QString getShortcut() const override { return "T"; }
    QCursor getCursor() const override { return Qt::IBeamCursor; }

    void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) override;

private:
    ToolManager* m_toolManager;
};

} // namespace QuickCanvas
