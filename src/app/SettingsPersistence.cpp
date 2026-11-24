#include "services/ModelCatalog.h"
#include "SpeechModelChoices.h"
#include "ShortcutRegistry.h"
#include "ToolbarStyle.h"
#include "ApiKeyFields.h"
#include <QTimer>
#include <QScrollArea>
#include <QScrollBar>
#include <QWheelEvent>
#include "CursorStyle.h"
#include "NotificationPreferences.h"
#include <QSignalBlocker>
#include "SettingsControls.h"
#include <QListWidget>
#include <QTabBar>
#include "GlassAppearance.h"
#include "HeaderAppearance.h"
#include "ThemeController.h"
#include "canvas/NodePresentation.h"
#include "DialogChrome.h"
#include "services/StoragePaths.h"
#include "../services/TripoClient.h"
#include "SettingsDialog.h"
#include "VectorIcons.h"
#include "Application.h"
#include "../canvas/CanvasWidget.h"
#include "../services/GeminiClient.h"
#include <QSettings>
#include <QFileDialog>
#include <QDir>
#include <QMessageBox>
#include <QScrollArea>
#include <memory>
#include <vector>
#include "rendering/NodeAppearance.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace UI {

void SettingsDialog::refreshSettings() {
    // Reuse the dialog, but read current preferences without triggering live saves.
    m_applying = true;
    std::vector<std::unique_ptr<QSignalBlocker>> blockers;
    for (auto *combo : findChildren<QComboBox *>())
        blockers.push_back(std::make_unique<QSignalBlocker>(combo));
    for (auto *check : findChildren<QCheckBox *>())
        blockers.push_back(std::make_unique<QSignalBlocker>(check));
    for (auto *slider : findChildren<QSlider *>())
        blockers.push_back(std::make_unique<QSignalBlocker>(slider));
    for (auto *edit : findChildren<QLineEdit *>())
        blockers.push_back(std::make_unique<QSignalBlocker>(edit));
    loadSettings();
    // Choice groups and value labels also need the refreshed values.
    blockers.clear();
    for (auto *combo : findChildren<QComboBox *>())
        emit combo->currentIndexChanged(combo->currentIndex());
    for (auto *slider : findChildren<QSlider *>())
        emit slider->valueChanged(slider->value());
    m_applying = false;
}

void SettingsDialog::loadSettings() {
    QSettings settings("PromptModifier2", "PromptModifierApp");
    m_geminiKeyEdit->setText(settings.value("gemini_api_key", "").toString());
    m_openaiKeyEdit->setText(settings.value("openai_api_key", "").toString());
    m_tripoKeyEdit->setText(settings.value("tripo_api_key", "").toString());
    m_themeCombo->setCurrentText(Theme::find(settings.value("theme", "Classic").toString()).name);
    m_themeBackgroundCheck->setChecked(settings.value("interface/theme_backgrounds",true).toBool());
    m_panelStyleCombo->setCurrentIndex(
        std::max(0, m_panelStyleCombo->findData(settings.value("interface/panel_style", "glass").toString())));
    m_glassShimmerCheck->setChecked(settings.value("interface/glass_shimmer_enabled", true).toBool());
    m_toolbarStyleCombo->setCurrentIndex(
        std::max(0, m_toolbarStyleCombo->findData(settings.value("interface/toolbar_style", "modern").toString())));
    m_toolbarAutoHideCheck->setChecked(settings.value("interface/toolbar_autohide", true).toBool());
    m_toolbarAutoHideCheck->setEnabled(m_toolbarStyleCombo->currentData().toString() == "modern");
    m_glassBorderCheck->setChecked(settings.value("interface/glass_border_enabled", true).toBool());
    const int glassColor =
        m_glassBorderColorCombo->findData(settings.value("interface/glass_border_color", "white").toString());
    m_glassBorderColorCombo->setCurrentIndex(glassColor >= 0 ? glassColor : 0);
    m_hoverHighlightCheck->setChecked(settings.value("interface/node_glow", true).toBool());
    m_smoothZoomCheck->setChecked(settings.value("interface/smooth_zoom",true).toBool());
    m_hoverBringToFrontCheck->setChecked(settings.value("interface/node_bring_to_front",settings.value("interface/node_glow",true)).toBool());
    m_nodeIconStyleCombo->setCurrentIndex(
        settings.value("interface/node_icon_style", "outline").toString() == "filled" ? 1 : 0);
    for (auto pair :
         {qMakePair(m_nodeButtonSizeCombo, settings.value("interface/node_button_size", 32).toInt()),
          qMakePair(m_nodeButtonRadiusCombo, settings.value("interface/node_button_radius", 7).toInt()),
          qMakePair(m_nodeFrameRadiusCombo, settings.value("interface/node_frame_radius", 15).toInt())}) {
        const int index = pair.first->findData(pair.second);
        pair.first->setCurrentIndex(index >= 0 ? index : pair.first == m_nodeButtonSizeCombo ? 0 : 2);
    }
    m_windowHeaderSizeCombo->setCurrentIndex(m_windowHeaderSizeCombo->findData(HeaderAppearance::size()));
    const int headerRadiusIndex = m_windowHeaderRadiusCombo->findData(
        settings.value("interface/window_header_button_radius", 7).toInt());
    m_windowHeaderRadiusCombo->setCurrentIndex(headerRadiusIndex >= 0 ? headerRadiusIndex : 2);
    m_cursorSkinCombo->setCurrentIndex(settings.value("interface/cursor_style","system").toString()=="rounded_gradient"?1:0);
    m_wireStyleCombo->setCurrentIndex(settings.value("interface/wire_style", 1).toInt());
    m_evenlySpacedPortsCheck->setChecked(settings.value("interface/evenly_spaced_ports", true).toBool());
    m_imageDropMenuCombo->setCurrentIndex(std::clamp(settings.value("interface/image_drop_menu",1).toInt(),0,2));
    m_imageDropDefaultCombo->setCurrentIndex(std::clamp(settings.value("interface/image_drop_default",0).toInt(),0,5));
    m_defaultTextModelCombo->setCurrentText(
        settings.value("models/default_text", m_defaultTextModelCombo->currentText()).toString());
    m_defaultImageModelCombo->setCurrentText(Services::Models::normalize(
        settings.value("models/default_image", m_defaultImageModelCombo->currentText()).toString()));
    m_defaultProModelCombo->setCurrentText(
        settings.value("models/default_pro", "gemini-3.1-pro-preview").toString());
    m_defaultEditorModelCombo->setCurrentText(Services::Models::normalize(
        settings.value("models/default_editor", "gemini-nano-banana-2.1").toString()));
    m_defaultSpeechModelCombo->setCurrentIndex(
        qMax(0, m_defaultSpeechModelCombo->findData(Services::Models::speechDefault())));
    m_temperatureSlider->setValue(settings.value("models/temperature", 70).toInt());
    m_soundCompleteCheck->setChecked(settings.value("sound/complete", true).toBool());
    m_soundErrorCheck->setChecked(settings.value("sound/error", true).toBool());
    m_soundVolumeSlider->setValue(settings.value("sound/volume", 75).toInt());
    m_autoBackupCheck->setChecked(settings.value("cloud/auto_backup", false).toBool());
    m_autosaveSlider->setValue(
        settings
            .value("autosave_interval_minutes",
                   std::max(1, (settings.value("autosave_interval", 30).toInt() + 59) / 60))
            .toInt());
    m_downloadPathEdit->setText(Services::StoragePaths::root());
    m_realtimeAutosave->setChecked(settings.value("autosave_realtime", false).toBool());
    m_autosaveSlider->setEnabled(!m_realtimeAutosave->isChecked());

    // Typography loading
    const auto fieldSize=settings.value("interface/node_field_font_size",9.5).toDouble();
    const QList<double> fieldSizes{8,9.5,10,11,12,14,16,18,24};
    m_nodeFieldFontSizeCombo->setCurrentIndex(qMax(0,int(fieldSizes.indexOf(fieldSize))));
    m_adaptiveNodeFieldFontCheck->setChecked(settings.value("interface/adaptive_node_field_font",false).toBool());
    m_adaptiveNodeTitleFontCheck->setChecked(settings.value("interface/adaptive_node_title_font",true).toBool());
    QString curMain = App::Application::getMainFontFamily();
    int idx = m_fontFamilyCombo->findText(curMain);
    if (idx >= 0)
        m_fontFamilyCombo->setCurrentIndex(idx);

    float curSize = App::Application::getMainFontSize();
    if (std::abs(curSize - 9.0f) < 0.2f)
        m_fontSizeCombo->setCurrentIndex(0);
    else if (std::abs(curSize - 9.5f) < 0.2f)
        m_fontSizeCombo->setCurrentIndex(1);
    else if (std::abs(curSize - 10.0f) < 0.2f)
        m_fontSizeCombo->setCurrentIndex(2);
    else if (std::abs(curSize - 10.5f) < 0.2f)
        m_fontSizeCombo->setCurrentIndex(3);
    else if (std::abs(curSize - 11.0f) < 0.2f)
        m_fontSizeCombo->setCurrentIndex(4);
    else if (std::abs(curSize - 12.0f) < 0.2f)
        m_fontSizeCombo->setCurrentIndex(5);
    else if (std::abs(curSize - 13.0f) < 0.2f)
        m_fontSizeCombo->setCurrentIndex(6);
    else if (std::abs(curSize - 14.0f) < 0.2f)
        m_fontSizeCombo->setCurrentIndex(7);
    else
        m_fontSizeCombo->setCurrentIndex(2);

    const auto savedStyle=App::Application::getMainFontStyle();
    if(m_fontStyleCombo->findText(savedStyle)<0)m_fontStyleCombo->addItem(savedStyle);
    m_fontStyleCombo->setCurrentText(savedStyle);
    m_notificationModeCombo->setCurrentIndex(int(NotificationPreferences::mode()));
    m_notificationDurationSlider->setValue(NotificationPreferences::seconds());
    // Tray loading
    QString closeAct = settings.value("tray/close_action", "ask").toString();
    bool minOnClose = settings.value("tray/minimize_to_tray_on_close", closeAct == "tray").toBool();
    m_minimizeToTrayCheck->setChecked(minOnClose);
    if (closeAct == "tray")
        m_closeActionCombo->setCurrentIndex(1);
    else if (closeAct == "quit")
        m_closeActionCombo->setCurrentIndex(2);
    else
        m_closeActionCombo->setCurrentIndex(0);

    QString minAct = settings.value("tray/minimize_action", "taskbar").toString();
    bool minOnMin = settings.value("tray/minimize_to_tray_on_minimize", minAct == "tray").toBool();
    m_minimizeToTrayOnMinCheck->setChecked(minOnMin);
    if (minAct == "tray")
        m_minimizeActionCombo->setCurrentIndex(1);
    else
        m_minimizeActionCombo->setCurrentIndex(0);
}

void SettingsDialog::saveSettings() {
    if (m_applying)
        return;
    if (auto *pending = qobject_cast<QTimer *>(property("pendingSaveTimer").value<QObject *>()))
        pending->stop();
    m_applying = true;
    QSettings settings("PromptModifier2", "PromptModifierApp");
    const bool notificationChanged =
        m_notificationModeCombo->currentIndex() != int(NotificationPreferences::mode()) ||
        m_notificationDurationSlider->value() != NotificationPreferences::seconds();
    bool changed = settings.value("tripo_api_key").toString() != m_tripoKeyEdit->text().trimmed();
    bool appearanceChanged = false;
    const auto store = [&](const QString &key, const QVariant &value) {
        if (settings.value(key) == value)
            return;
        settings.setValue(key, value);
        changed = true;
        if (key == "theme" || key.startsWith("interface/"))
            appearanceChanged = true;
    };
    const bool keysChanged = settings.value("gemini_api_key").toString() != m_geminiKeyEdit->text().trimmed() ||
                             settings.value("openai_api_key").toString() != m_openaiKeyEdit->text().trimmed() ||
                             settings.value("tripo_api_key").toString() != m_tripoKeyEdit->text().trimmed();
    store("gemini_api_key", m_geminiKeyEdit->text().trimmed());
    store("openai_api_key", m_openaiKeyEdit->text().trimmed());
    Services::TripoClient::instance().setApiKey(m_tripoKeyEdit->text().trimmed());
    store("theme", m_themeCombo->currentText());
    store("interface/theme_backgrounds",m_themeBackgroundCheck->isChecked());
    ThemeController::instance().apply(m_themeCombo->currentText(),m_themeBackgroundCheck->isChecked());
    store("interface/panel_style", m_panelStyleCombo->currentData());
    store("interface/glass_border_enabled", m_glassBorderCheck->isChecked());
    store("interface/glass_border_color", m_glassBorderColorCombo->currentData());
    store("interface/glass_shimmer_enabled", m_glassShimmerCheck->isChecked());
    store("interface/toolbar_style", m_toolbarStyleCombo->currentData());
    store("interface/toolbar_autohide", m_toolbarAutoHideCheck->isChecked());
    GlassAppearance::load();
    store("interface/node_glow", m_hoverHighlightCheck->isChecked());
    store("interface/node_bring_to_front",m_hoverBringToFrontCheck->isChecked());
    store("interface/smooth_zoom",m_smoothZoomCheck->isChecked());
    store("interface/node_icon_style", m_nodeIconStyleCombo->currentData());
    Rendering::NodeAppearance::glowEnabled = m_hoverHighlightCheck->isChecked();
    Rendering::NodeAppearance::hoverBringToFront=m_hoverBringToFrontCheck->isChecked();
    Rendering::NodeAppearance::filledIcons = m_nodeIconStyleCombo->currentData() == "filled";
    const bool geometryChanged =
        Canvas::NodeVisualGeometry::buttonSize != m_nodeButtonSizeCombo->currentData().toInt();
    Canvas::NodeVisualGeometry::buttonSize = m_nodeButtonSizeCombo->currentData().toInt();
    Canvas::NodeVisualGeometry::controlRadius = m_nodeButtonRadiusCombo->currentData().toInt();
    Canvas::NodeVisualGeometry::frameRadius = m_nodeFrameRadiusCombo->currentData().toInt();
    const bool headerChanged = HeaderAppearance::size() != m_windowHeaderSizeCombo->currentData().toInt() ||
                               settings.value("interface/window_header_button_radius", 7).toInt() !=
                                   m_windowHeaderRadiusCombo->currentData().toInt();
    store("interface/window_header_button_size", m_windowHeaderSizeCombo->currentData());
    store("interface/window_header_button_radius", m_windowHeaderRadiusCombo->currentData());
    if (headerChanged)
        HeaderAppearance::notify();
    store("interface/node_button_size", Canvas::NodeVisualGeometry::buttonSize);
    store("interface/node_button_radius", Canvas::NodeVisualGeometry::controlRadius);
    store("interface/node_frame_radius", Canvas::NodeVisualGeometry::frameRadius);
    UI::CursorStyle::instance().setRounded(m_cursorSkinCombo->currentIndex()==1);
    store("interface/wire_style", m_wireStyleCombo->currentIndex());
    store("interface/evenly_spaced_ports", m_evenlySpacedPortsCheck->isChecked());
    store("interface/image_drop_menu",m_imageDropMenuCombo->currentIndex());
    store("interface/image_drop_default",m_imageDropDefaultCombo->currentIndex());
    store("models/default_text", m_defaultTextModelCombo->currentText());
    store("models/default_image", m_defaultImageModelCombo->currentText());
    store("models/default_pro", m_defaultProModelCombo->currentText());
    store("models/default_editor", m_defaultEditorModelCombo->currentText());
    store("models/default_speech", m_defaultSpeechModelCombo->currentData());
    store("models/temperature", m_temperatureSlider->value());
    store("sound/complete", m_soundCompleteCheck->isChecked());
    store("sound/error", m_soundErrorCheck->isChecked());
    store("sound/volume", m_soundVolumeSlider->value());
    store("cloud/auto_backup", m_autoBackupCheck->isChecked());
    if (appearanceChanged)
        for (auto *widget : QApplication::allWidgets())
            if (auto *canvas = qobject_cast<CanvasWidget *>(widget)) {
                canvas->setGlassEnabled(m_panelStyleCombo->currentData().toString() == "glass");
                if (!Rendering::NodeAppearance::glowEnabled)
                    for (const auto &[id, entity] : canvas->getScene().getAllEntities())
                        entity->setHovered(false);
                if (geometryChanged)
                    for (const auto &[id, entity] : canvas->getScene().getAllEntities())
                        if (auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity)) {
                            node->updatePortLayout();
                            if (node->isCollapsed() && node->getKind() != Canvas::NodeKind::RerouteDot) {
                                auto bounds = node->getBounds();
                                bounds.height = node->getHeaderHeight();
                                canvas->getScene().updateEntityBounds(id, bounds);
                            }
                        }
                canvas->update();
            }
    store("autosave_interval_minutes", m_autosaveSlider->value());
    store("autosave_interval", m_autosaveSlider->value() * 60);
    store("autosave_realtime", m_realtimeAutosave->isChecked());

    // Tray saving
    QString closeStr = "ask";
    if (m_closeActionCombo->currentIndex() == 1)
        closeStr = "tray";
    else if (m_closeActionCombo->currentIndex() == 2)
        closeStr = "quit";
    store("tray/close_action", closeStr);
    store("tray/minimize_to_tray_on_close", m_minimizeToTrayCheck->isChecked());

    QString minStr = (m_minimizeActionCombo->currentIndex() == 1) ? "tray" : "taskbar";
    store("tray/minimize_action", minStr);
    store("tray/minimize_to_tray_on_minimize", m_minimizeToTrayOnMinCheck->isChecked());

    // Save & apply typography
    const QList<double> fieldSizes{8,9.5,10,11,12,14,16,18,24};
    store("interface/node_field_font_size",fieldSizes.value(m_nodeFieldFontSizeCombo->currentIndex(),9.5));
    store("interface/adaptive_node_field_font",m_adaptiveNodeFieldFontCheck->isChecked());
    store("interface/adaptive_node_title_font",m_adaptiveNodeTitleFontCheck->isChecked());
    if(appearanceChanged) {
        UI::ToolbarStyle::load();
        if(UI::ToolbarStyle::onChanged)UI::ToolbarStyle::onChanged();
        Canvas::NodePresentation::load();
        for(auto* widget:QApplication::allWidgets())if(auto* canvas=qobject_cast<CanvasWidget*>(widget)){canvas->setWireStyle(m_wireStyleCombo->currentIndex());canvas->refreshAllNodes();}
    }
    QString chosenFamily = m_fontFamilyCombo->currentText();
    float chosenSize = 10.0f;
    int sIdx = m_fontSizeCombo->currentIndex();
    if (sIdx == 0)
        chosenSize = 9.0f;
    else if (sIdx == 1)
        chosenSize = 9.5f;
    else if (sIdx == 2)
        chosenSize = 10.0f;
    else if (sIdx == 3)
        chosenSize = 10.5f;
    else if (sIdx == 4)
        chosenSize = 11.0f;
    else if (sIdx == 5)
        chosenSize = 12.0f;
    else if (sIdx == 6)
        chosenSize = 13.0f;
    else if (sIdx == 7)
        chosenSize = 14.0f;

    const auto chosenStyle=m_fontStyleCombo->currentText();

    if (chosenFamily != App::Application::getMainFontFamily() ||
        chosenSize != App::Application::getMainFontSize()) {
        App::Application::setMainFontFamily(chosenFamily, chosenSize);
        changed = true;
    }
    if(chosenStyle!=App::Application::getMainFontStyle()) {
        App::Application::setMainFontStyle(chosenStyle);changed=true;
    }
    Services::GeminiClient::instance().setApiKey(m_geminiKeyEdit->text().trimmed());
    if (changed)
        settings.sync();
    NotificationPreferences::set(NotificationPreferences::Mode(m_notificationModeCombo->currentIndex()), m_notificationDurationSlider->value());
    m_applying = false;
    if (keysChanged)
        ApiKeyStore::instance().publish(this);
    if (changed || notificationChanged)
        emit preferencesChanged();
}

void SettingsDialog::connectLiveSettings() {
    // Coalesce bursts (slider drags, typing) into one save; each save restyles and refreshes every node.
    auto *saveTimer = new QTimer(this);
    saveTimer->setSingleShot(true);
    saveTimer->setInterval(150);
    connect(saveTimer, &QTimer::timeout, this, [this] { saveSettings(); });
    const auto scheduleSave = [saveTimer] { saveTimer->start(); };
    // Theme switches start the transition animation at once; the restyle and the save run behind it.
    const auto switchTheme = [this, saveTimer] {
        if (m_applying)
            return;
        saveTimer->stop();
        ThemeController::instance().apply(m_themeCombo->currentText(), m_themeBackgroundCheck->isChecked(),
                                          [self = QPointer<SettingsDialog>(this)] { if (self) self->saveSettings(); });
    };
    connect(m_themeCombo, &QComboBox::currentIndexChanged, this, switchTheme);
    connect(m_themeBackgroundCheck, &QCheckBox::toggled, this, switchTheme);
    for (auto *combo : findChildren<QComboBox *>())
        if(combo->objectName()!="fontFamilyStyles" && combo!=m_themeCombo)connect(combo, &QComboBox::currentIndexChanged, this, scheduleSave);
    for (auto *check : findChildren<QCheckBox *>())
        if(check!=m_themeBackgroundCheck)connect(check, &QCheckBox::toggled, this, scheduleSave);
    // Wheel scrolls the page past a slider; Ctrl+wheel moves it.
    struct WheelGuard final : QObject {
        using QObject::QObject;
        bool eventFilter(QObject *object, QEvent *event) override {
            if (event->type() != QEvent::Wheel)
                return false;
            auto *wheel = static_cast<QWheelEvent *>(event);
            if (wheel->modifiers() & Qt::ControlModifier)
                return false;
            auto *slider = qobject_cast<QWidget *>(object);
            for (auto *parent = slider ? slider->parentWidget() : nullptr; parent; parent = parent->parentWidget())
                if (auto *area = qobject_cast<QScrollArea *>(parent)) {
                    QApplication::sendEvent(area->verticalScrollBar(), event);
                    break;
                }
            return true;
        }
    };
    auto *wheelGuard = new WheelGuard(this);
    for (auto *combo : findChildren<QComboBox *>())
        combo->installEventFilter(wheelGuard);
    for (auto *slider : findChildren<QSlider *>()) {
        slider->installEventFilter(wheelGuard);
        connect(slider, &QSlider::valueChanged, this, scheduleSave);
    }
    for (auto *edit : {m_geminiKeyEdit, m_openaiKeyEdit, m_tripoKeyEdit})
        connect(edit, &QLineEdit::textChanged, this, scheduleSave);
    setProperty("pendingSaveTimer", QVariant::fromValue<QObject *>(saveTimer));
    connect(m_downloadPathEdit, &QLineEdit::editingFinished, this, [this] {
        QString error;
        if (Services::StoragePaths::prepareRoot(m_downloadPathEdit->text().trimmed(), &error)) {
            QSettings settings("PromptModifier2", "PromptModifierApp");
            const auto path = QDir::cleanPath(m_downloadPathEdit->text().trimmed());
            settings.setValue("storage/root_directory", path);
            settings.setValue("download_path", path);
            saveSettings();
        } else {
            m_downloadPathEdit->setToolTip(error);
            m_downloadPathEdit->setText(Services::StoragePaths::root());
        }
    });
}

void SettingsDialog::onSaveAndClose() {
    QString error;
    if (!Services::StoragePaths::prepareRoot(m_downloadPathEdit->text().trimmed(), &error)) {
        QMessageBox::warning(this, "Storage folder", error);
        return;
    }
    saveSettings();
    accept();
}

} // namespace UI
