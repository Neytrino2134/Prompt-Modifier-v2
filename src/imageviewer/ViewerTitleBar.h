#pragma once
#include <QWidget>

class QLabel;
class QPushButton;

namespace ImageViewerApp {
// Custom caption in PromptModifier's header style: logo and title, capture and
// clipboard actions, and the same nine-button window control block as the canvas
// app (pin, size presets, screen halves, full screen, clean view, min/max/close).
// The window owns the behaviour; this widget only reports clicks.
class ViewerTitleBar final:public QWidget {
    Q_OBJECT
public:
    explicit ViewerTitleBar(QWidget* parent=nullptr);
    void setFileName(const QString& name);
    void setWindowStates(bool maximized,bool pinned,bool cleanView);
    // True where a press should drag the window: empty space and decorative labels.
    bool isCaption(QPoint local) const;
signals:
    void screenshotRequested();
    void clipboardHubRequested();
    void pinToggled(bool pinned);
    void sizeCycleRequested();
    void placementRequested(int direction);
    void fullScreenRequested();
    void cleanViewToggled(bool clean);
    void minimizeRequested();
    void maximizeRequested();
    void closeRequested();
private:
    QLabel* m_fileName=nullptr;
    QPushButton* m_pin=nullptr;
    QPushButton* m_cleanView=nullptr;
    QPushButton* m_maximize=nullptr;
};
}
