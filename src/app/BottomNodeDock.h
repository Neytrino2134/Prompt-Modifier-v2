#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QWidget>
#include <QPushButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QFrame>
#include <QButtonGroup>
#include <vector>
#include "VectorIcons.h"
#include "../canvas/NodeEntity.h"

namespace UI {

enum class ToolbarViewMode {
    Full,
    Simple,
    Analysis,
    Video,
    Characters
};

enum class DockGroupType {
    Catalog,
    General,
    Input,
    Processing,
    Character,
    Output,
    AiTools,
    Scripts,
    Video,
    ThreeD,
    Games,
    File
};

class BottomNodeDock : public QWidget {
    Q_OBJECT

public:
    explicit BottomNodeDock(QWidget* parent = nullptr);
    ~BottomNodeDock() override = default;

    void setViewMode(ToolbarViewMode mode);
    ToolbarViewMode getViewMode() const { return m_currentMode; }

signals:
    void spawnNodeRequested(Canvas::NodeKind kind);
    void openSearchRequested();
    void openCatalogRequested();
    void openHistoryRequested();
    void openQueueRequested();
    void runPipelineRequested();
    void saveRequested();
    void loadRequested();
    void dockToggled();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void setupUi();
    QWidget* createGroup(const QString& title, const QList<QWidget*>& buttons, QLabel** outLabel);
    QPushButton* createNodeBtn(IconType iconType, const QString& title, Canvas::NodeKind kind, const QString& tooltip = "");
    QPushButton* createActionBtn(IconType iconType, const QString& title, const QString& tooltip = "");
    bool isGroupVisible(DockGroupType group, ToolbarViewMode mode) const;
    void addGroupWithSeparator(DockGroupType groupType, const QString& title, const QList<QWidget*>& buttons, QHBoxLayout* mainLayout);
    void toggleCompactControls();

    ToolbarViewMode m_currentMode{ToolbarViewMode::Simple};
    bool m_isControlsHidden{false};

    QWidget* m_topPillWidget{nullptr};
    QWidget* m_mainDockWidget{nullptr};
    QButtonGroup* m_topModeGroup{nullptr};
    std::vector<QPushButton*> m_modeButtons;
    QFrame* m_miniSep{nullptr};
    QPushButton* m_eyeBtn{nullptr};
    QPushButton* m_collapseBtn{nullptr};

    struct GroupItem {
        DockGroupType type;
        QWidget* container{nullptr};
        QLabel* titleLabel{nullptr};
        QWidget* separator{nullptr};
    };
    std::vector<GroupItem> m_groups;
};

} // namespace UI
