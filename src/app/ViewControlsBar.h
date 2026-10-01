#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QWidget>
#include <QPushButton>
#include <QSlider>
#include <QLabel>
#include <QHBoxLayout>
#include <QButtonGroup>
#include <QPainter>
#include <QPaintEvent>
#include "VectorIcons.h"

namespace UI {

class ViewControlsBar : public QWidget {
    Q_OBJECT

public:
    explicit ViewControlsBar(QWidget* parent = nullptr);
    ~ViewControlsBar() override = default;

    void updateZoom(float zoom);

signals:
    void zoomInRequested();
    void zoomOutRequested();
    void zoomSliderChanged(float zoom);
    void resetZoomRequested();
    void frameViewRequested();
    void snapToGridToggled(bool enabled);
    void wireStyleToggled(bool orthogonal);
    void saveProjectRequested();
    void loadProjectRequested();
    void clearCanvasRequested();
    void previewToggled();
    void controlsBarToggled();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void setupUi();

    QPushButton* m_collapseBtn{nullptr};
    QWidget* m_contentWidget{nullptr};
    QPushButton* m_previewBtn{nullptr};
    QPushButton* m_frameBtn{nullptr};
    QSlider* m_zoomSlider{nullptr};
    QLabel* m_zoomLabel{nullptr};
    QPushButton* m_snapBtn{nullptr};
    QPushButton* m_crosshairBtn{nullptr};
    QPushButton* m_splineWireBtn{nullptr};
    QPushButton* m_orthoWireBtn{nullptr};
    QPushButton* m_clearBtn{nullptr};
    QPushButton* m_saveBtn{nullptr};
    QPushButton* m_loadBtn{nullptr};

    QButtonGroup* m_wireGroup{nullptr};
    bool m_isUpdatingSlider{false};
};

} // namespace UI
