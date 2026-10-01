#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QWidget>
#include <QPushButton>
#include <QSlider>
#include <QLabel>
#include <QHBoxLayout>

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

private:
    void setupUi();

    QPushButton* m_zoomOutBtn{nullptr};
    QPushButton* m_zoomInBtn{nullptr};
    QSlider* m_zoomSlider{nullptr};
    QLabel* m_zoomLabel{nullptr};
    QPushButton* m_resetZoomBtn{nullptr};
    QPushButton* m_frameBtn{nullptr};
    QPushButton* m_snapBtn{nullptr};
    QPushButton* m_wireStyleBtn{nullptr};
    QPushButton* m_saveBtn{nullptr};
    QPushButton* m_loadBtn{nullptr};
    QPushButton* m_clearBtn{nullptr};

    bool m_isUpdatingSlider{false};
};

} // namespace UI
