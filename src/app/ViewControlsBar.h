#include "ToolPanelSurface.h"
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QWidget>
#include <QVariantAnimation>
#include <QPushButton>
#include <QSlider>
#include <QLabel>
#include <QHBoxLayout>
#include <QButtonGroup>
#include "VectorIcons.h"

namespace UI {

class ViewControlsBar : public ToolPanelSurface {
    Q_OBJECT

public:
    explicit ViewControlsBar(QWidget* parent = nullptr);
    ~ViewControlsBar() override = default;

    void updateZoom(float zoom);
    void setSnapToGrid(bool enabled);
    void setSmartGuides(bool enabled);
    void setOrthogonalWire(bool orthogonal);
    void setWireStyle(int style);
    void setDollyZoomActive(bool active);
    bool isDollyZoomActive() const;

    // Modern style: docks to the left/bottom window edges, shows the pin button, auto-hides.
    void applyToolbarStyle(bool flushLeft, bool flushBottom);

    Qt::Orientation orientation() const { return m_orientation; }
    void setOrientation(Qt::Orientation orientation);

signals:
    void zoomInRequested();
    void zoomOutRequested();
    void zoomSliderChanged(float zoom);
    void resetZoomRequested();
    void resetCameraRequested();
    void frameViewRequested();
    void dollyZoomToggled(bool active);
    void snapToGridToggled(bool enabled);
    void smartGuidesToggled(bool enabled);
    void wireStyleToggled(bool orthogonal);
    void wireStyleChanged(int style);
    void saveProjectRequested();
    void loadProjectRequested();
    void clearCanvasRequested();
    void previewToggled();
    void controlsBarToggled();

private:
    void setupUi();
    void rebuildLayout();
    void updateCollapseIcon();

    QPushButton* m_collapseBtn{nullptr};
    QPushButton* m_pinBtn{nullptr};
    std::function<void()> m_refreshPin;
    QWidget* m_contentWidget{nullptr};
    QVariantAnimation* m_slideAnim{nullptr};
    QRect m_morphFrom; // bar geometry when the collapse/expand started
    void setContentExpanded(bool show);
    QPushButton* m_resetCameraBtn{nullptr};
    QPushButton* m_dollyZoomBtn{nullptr};
    QPushButton* m_zoomOutBtn{nullptr};
    QSlider* m_zoomSlider{nullptr};
    QPushButton* m_zoomInBtn{nullptr};
    QPushButton* m_zoomBadgeBtn{nullptr};
    QPushButton* m_snapBtn{nullptr};
    QPushButton* m_smartGuidesBtn{nullptr};
    QPushButton* m_splineWireBtn{nullptr};
    QPushButton* m_orthoWireBtn{nullptr};
    QPushButton* m_straightWireBtn{nullptr};
    QPushButton* m_clearBtn{nullptr};
    QFrame* m_sep1{nullptr};
    QFrame* m_sep2{nullptr};

    QBoxLayout* m_rootLayout{nullptr};
    QBoxLayout* m_contentLayout{nullptr};

    QButtonGroup* m_wireGroup{nullptr};
    bool m_isUpdatingSlider{false};
    Qt::Orientation m_orientation{Qt::Vertical};
};

} // namespace UI
