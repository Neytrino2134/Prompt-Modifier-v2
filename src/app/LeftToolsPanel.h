#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QWidget>
#include <QPushButton>
#include <QVBoxLayout>
#include <QButtonGroup>
#include <QPainter>
#include <QPaintEvent>
#include "VectorIcons.h"

namespace UI {

enum class CanvasTool {
    Edit,
    Cutter,
    Selection,
    Reroute
};

class LeftToolsPanel : public QWidget {
    Q_OBJECT

public:
    explicit LeftToolsPanel(QWidget* parent = nullptr);
    ~LeftToolsPanel() override = default;

    CanvasTool getActiveTool() const { return m_activeTool; }
    void setActiveTool(CanvasTool tool);

signals:
    void toolChanged(CanvasTool tool);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void setupUi();
    QPushButton* createToolButton(IconType iconType, const QString& tooltip, const QString& shortcut, CanvasTool tool);

    CanvasTool m_activeTool{CanvasTool::Edit};
    QButtonGroup* m_buttonGroup{nullptr};
    bool m_isPinned{true};
};

} // namespace UI
