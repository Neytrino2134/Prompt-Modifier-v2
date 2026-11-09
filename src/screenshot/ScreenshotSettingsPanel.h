#pragma once
#include <QDialog>
#include <QWidget>

class QComboBox;
class QLineEdit;
class QRadioButton;

namespace ScreenshotTool {
// The "ScreenShots" options: global hotkeys, monitor for full-screen capture, save folder.
// Used by the Settings dialog of PromptModifier2 and by the tool's own window; both write the same settings.
class ScreenshotSettingsPanel final : public QWidget {
    Q_OBJECT
public:
    explicit ScreenshotSettingsPanel(QWidget* parent = nullptr);
private:
    void applyFolder();
    QComboBox* m_display{};
    QRadioButton* m_defaultFolder{};
    QRadioButton* m_customFolder{};
    QLineEdit* m_folderEdit{};
};

// Stand-alone window with only the ScreenShots page (opened from the capture overlay).
class ScreenshotSettingsWindow final : public QDialog {
    Q_OBJECT
public:
    explicit ScreenshotSettingsWindow(QWidget* parent = nullptr);
protected:
    void showEvent(QShowEvent* event) override;
};
}
