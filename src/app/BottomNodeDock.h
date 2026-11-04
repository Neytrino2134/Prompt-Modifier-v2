#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QObject>
#include <QWidget>
#include <QPushButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QFrame>
#include <QButtonGroup>
#include <QElapsedTimer>
#include <vector>
#include "VectorIcons.h"
#include "../canvas/NodeEntity.h"

class QVariantAnimation;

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

class BottomNodeDock : public QObject {
    Q_OBJECT

public:
    explicit BottomNodeDock(QWidget* parent = nullptr);
    ~BottomNodeDock() override = default;

    void setViewMode(ToolbarViewMode mode);
    ToolbarViewMode getViewMode() const { return m_currentMode; }

    QWidget* getTopPillWidget() const { return m_topPillWidget; }
    QWidget* getMainDockWidget() const { return m_mainDockWidget; }
    void reposition(int winW, int winH, int bottomMargin = 16);
    void setVisible(bool visible);
    void setCatalogVisible(bool visible);

signals:
    void spawnNodeRequested(Canvas::NodeKind kind);
    void openSearchRequested();
    void openCatalogRequested();
    void openHistoryRequested();
    void openQueueRequested();
    void runPipelineRequested();
    void saveRequested();
    void saveCanvasRequested();
    void loadRequested();
    void dockToggled();

private:
    void setupUi(QWidget* parent);
    QWidget* createGroup(const QString& title, const QList<QWidget*>& buttons, QLabel** outLabel);
    QPushButton* createNodeBtn(IconType iconType, const QString& title, Canvas::NodeKind kind, const QString& tooltip = "", const QString& shortcut = "");
    QPushButton* createActionBtn(IconType iconType, const QString& title, const QString& tooltip = "", const QString& shortcut = "");
    bool isGroupVisible(DockGroupType group, ToolbarViewMode mode) const;
    void addGroupWithSeparator(DockGroupType groupType, const QString& title, const QList<QWidget*>& buttons, QLayout* mainLayout);
    void toggleCompactControls();
    bool paletteHeadingHidden() const;
    void setPaletteExpanded(bool show);
    void tickAutoHide();
    void reflowGroups(int availableWidth);
    static double smoothStep(double t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
    // Panel position along the slide phase of the track (0 = in place, 1 = hidden below).
    double slideEased() const { return m_slide; }

    ToolbarViewMode m_currentMode{ToolbarViewMode::Simple};
    bool m_isControlsHidden{false};

    QWidget* m_topPillWidget{nullptr};
    QWidget* m_mainDockWidget{nullptr};
    QButtonGroup* m_topModeGroup{nullptr};
    std::vector<QPushButton*> m_modeButtons;
    QFrame* m_miniSep{nullptr};
    QPushButton* m_catalogButton{nullptr};
    QPushButton* m_eyeBtn{nullptr};
    QPushButton* m_collapseBtn{nullptr};
    QPushButton* m_pinBtn{nullptr};
    class QTimer* m_hoverTimer{nullptr};
    QElapsedTimer m_leave;
    bool m_pinned{false};
    std::vector<int> m_lastRowOf;
    int m_flowBudget{100000};
    // 1 only while the palette is being shown: the layout pass then keeps it below the canvas edge.
    double m_slide{0.0};
    bool m_paletteHidden{false}; // where a running hide/show motion is heading
    struct SlideGeo { int dockY{0}, dockH{0}, bottomMargin{0}, openPillY{0}, closedPillY{0}; bool valid{false}; } m_slideGeo;

    struct GroupItem {
        DockGroupType type;
        QWidget* container{nullptr};
        QLabel* titleLabel{nullptr};
        QWidget* separator{nullptr};
    };
    std::vector<GroupItem> m_groups;
};

} // namespace UI
