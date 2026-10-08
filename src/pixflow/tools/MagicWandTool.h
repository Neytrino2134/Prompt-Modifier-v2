#pragma once

#include "ITool.h"

namespace QuickCanvas {

class ToolManager;

class MagicWandTool : public ITool {
public:
    explicit MagicWandTool(ToolManager* toolManager);
    ~MagicWandTool() override = default;

    ToolType getType() const override { return ToolType::MagicWand; }
    QString getName() const override { return "Magic Wand"; }
    QString getLocalizedName() const override { return "Волшебная палочка"; }
    QString getShortcut() const override { return "W"; }

    void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) override;

private:
    ToolManager* m_toolManager;
};

} // namespace QuickCanvas
