#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QDialog>
#include <QTabWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QSlider>
#include <QCheckBox>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>

#include <QMouseEvent>
#include <QPoint>

namespace UI {

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget* parent = nullptr);
    ~SettingsDialog() override = default;
    void refreshSettings();
    void openApiPage();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private slots:
    void onSaveAndClose();
    void onTestGeminiKey();
    void onBrowseDownloadPath();

private:
    void connectLiveSettings();
    void setupUi();
    QWidget* createApiTab();
    QWidget* createAppearanceTab();
    QWidget* createAutosaveTab();
    QWidget* createModelsTab();
    QWidget* createSoundTab();
    QWidget* createCloudTab();
    QWidget* createTrayTab();

    void loadSettings();
    void saveSettings();

    QTabWidget* m_tabWidget{nullptr};

    // Tab 1: API
    QLineEdit* m_geminiKeyEdit{nullptr};
    QLineEdit* m_openaiKeyEdit{nullptr};
    QLineEdit* m_tripoKeyEdit{nullptr};
    QLabel* m_geminiStatusLabel{nullptr};

    // Tab 2: Appearance & Typography
    QComboBox* m_themeCombo{nullptr};
    QCheckBox* m_themeBackgroundCheck{nullptr};
    QCheckBox* m_glassShimmerCheck{nullptr};
    QCheckBox* m_glassBorderCheck{nullptr};
    QComboBox* m_glassBorderColorCombo{nullptr};
    QComboBox* m_panelStyleCombo{nullptr};
    QComboBox* m_toolbarStyleCombo{nullptr};
    QCheckBox* m_toolbarAutoHideCheck{nullptr};
    QComboBox* m_nodeIconStyleCombo{nullptr};
    QComboBox* m_windowHeaderSizeCombo{nullptr};
    QComboBox* m_windowHeaderRadiusCombo{nullptr};
    QComboBox* m_nodeButtonSizeCombo{nullptr};
    QComboBox* m_nodeButtonRadiusCombo{nullptr};
    QComboBox* m_nodeFrameRadiusCombo{nullptr};
    QComboBox* m_cursorSkinCombo{nullptr};
    QComboBox* m_wireStyleCombo{nullptr};
    QCheckBox* m_evenlySpacedPortsCheck{nullptr};
    QComboBox* m_imageDropMenuCombo{nullptr};
    QComboBox* m_imageDropDefaultCombo{nullptr};
    QCheckBox* m_hoverHighlightCheck{nullptr};
    QCheckBox* m_hoverBringToFrontCheck{nullptr};
    QCheckBox* m_smoothZoomCheck{nullptr};
    QComboBox* m_fontFamilyCombo{nullptr};
    QComboBox* m_fontSizeCombo{nullptr};
    QComboBox* m_nodeFieldFontSizeCombo{nullptr};
    QCheckBox* m_adaptiveNodeFieldFontCheck{nullptr};
    QCheckBox* m_adaptiveNodeTitleFontCheck{nullptr};
    QComboBox* m_fontStyleCombo{nullptr};

    // Tab 3: Autosave & Storage
    QSlider* m_autosaveSlider{nullptr};
    QCheckBox* m_realtimeAutosave{nullptr};
    QLabel* m_autosaveLabel{nullptr};
    QLineEdit* m_downloadPathEdit{nullptr};

    // Tab 4: Models
    QComboBox* m_defaultTextModelCombo{nullptr};
    QComboBox* m_defaultImageModelCombo{nullptr};
    QComboBox* m_defaultProModelCombo{nullptr};
    QComboBox* m_defaultEditorModelCombo{nullptr};
    QComboBox* m_defaultSpeechModelCombo{nullptr};
    QSlider* m_temperatureSlider{nullptr};
    QLabel* m_temperatureLabel{nullptr};

    // Tab 5: Sound
    QComboBox* m_notificationModeCombo{nullptr};
    QSlider* m_notificationDurationSlider{nullptr};
    QLabel* m_notificationDurationLabel{nullptr};
    QCheckBox* m_soundCompleteCheck{nullptr};
    QCheckBox* m_soundErrorCheck{nullptr};
    QSlider* m_soundVolumeSlider{nullptr};
    QLabel* m_soundVolumeLabel{nullptr};

    // Tab 6: Cloud
    QCheckBox* m_autoBackupCheck{nullptr};

    // Tab 7: Tray
    QCheckBox* m_minimizeToTrayCheck{nullptr};
    QCheckBox* m_minimizeToTrayOnMinCheck{nullptr};
    QComboBox* m_closeActionCombo{nullptr};
    QComboBox* m_minimizeActionCombo{nullptr};

    // Action buttons
    QPushButton* m_saveBtn{nullptr};
    QPushButton* m_cancelBtn{nullptr};

    QPoint m_dragPos;
    bool m_isDragging{false};
    bool m_applying{false};
signals:
    void preferencesChanged();
};

} // namespace UI
