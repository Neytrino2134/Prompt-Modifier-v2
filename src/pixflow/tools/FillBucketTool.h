#pragma once

#include "ITool.h"

namespace QuickCanvas {

class ToolManager;

class FillBucketTool : public ITool {
public:
    explicit FillBucketTool(ToolManager* toolManager);
    ~FillBucketTool() override = default;

    ToolType getType() const override { return ToolType::FillBucket; }
    QString getName() const override { return "Fill Bucket"; }
    QString getLocalizedName() const override { return "Заливка"; }
    QString getShortcut() const override { return "G"; }

    void mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) override;

private:
    ToolManager* m_toolManager;
};

} // namespace QuickCanvas
