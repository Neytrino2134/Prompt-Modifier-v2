#include "GenerationPanels.h"
#include "PromptLibraryPanel.h"
#include "DictationDialog.h"
#include "canvas/TextInputLayout.h"
#include <QTemporaryDir>
#include "ClipboardHub.h"
#include "GenerationOptionPanel.h"
#include "services/ModelCatalog.h"
#include <QTreeWidget>
#include <QKeySequenceEdit>
#include <QElapsedTimer>
#include <iostream>
#include "../services/ClipboardHistory.h"
#include <QListWidget>
#include "GlassAppearance.h"
#include "HeaderAppearance.h"
#include "HeaderActionRow.h"
#include "services/StoragePaths.h"
#include "MainWindow.h"
#include "MainWindowUiTypes.h"
#include "NotificationCenter.h"
#include "ImageEditorModal.h"
#include "ImageEditorSettingsDialog.h"
#include "../rendering/NodeUiRenderer.h"
#include "../canvas/EditorCanvasPaging.h"
#include "../canvas/ImageEditorLayout.h"
#include "../canvas/ImageOutputLayout.h"
#include "Application.h"
#include "ApiKeyDialog.h"
#include "SettingsDialog.h"
#include "HistoryModal.h"
#include "CatalogModal.h"
#include "PromptLibraryDialog.h"
#include <QEventLoop>
#include <QTimer>
#include <QScrollBar>
#include <QSettings>
#include <QStyleOptionButton>
#include "rendering/NodeAppearance.h"
#include <QSlider>
#include <cmath>
#include "TaskQueueModal.h"
#include "StatisticsModal.h"
#include "WelcomeScreenDialog.h"
#include "ImageViewerModal.h"
#include "HelpModal.h"
#include "../commands/EntityCommands.h"
#include "../services/GraphExecutionEngine.h"
#include "../services/ImageRecipeRestore.h"
#include "../services/BatchImageService.h"
#include "../serialization/SceneSerializer.h"
#include "../canvas/NodeFactory.h"

#include <QMenuBar>
#include <QMenu>
#include <QStatusBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QApplication>
#include <QClipboard>
#include <QMimeData>
#include <QScopeGuard>
#include "../pixflow/capture/CaptureOverlayWidget.h"
#include <QStyleFactory>
#include <QStandardPaths>
#include <QDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>
#include <QKeyEvent>
#include <QGraphicsDropShadowEffect>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

namespace App {

bool MainWindow::verifyNativePreferences(QString *error, UI::SettingsDialog &preferences) {
    auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    auto settleFrames = [](int ms) {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    };
    QElapsedTimer settingsTimer;
    if (preferences.findChildren<QKeySequenceEdit *>().size() != 0)
        return fail("Hidden shortcut editor was built eagerly.");
    if (preferences.findChild<QWidget *>("defaultTextModelCards")->findChildren<QPushButton *>().size() != 0)
        return fail("Hidden model cards were built eagerly.");
    auto *notificationSwitch = preferences.findChild<QCheckBox *>("notificationsEnabled");
    auto *notificationDuration = preferences.findChild<QSlider *>("notificationDurationSeconds");
    auto *notificationBell = m_appHeader->findChild<QPushButton *>("notificationsToggleButton");
    if (!notificationSwitch || !notificationDuration || !notificationBell)
        return fail("Notification controls missing.");
    notificationSwitch->setChecked(false);
    if (notificationBell->isChecked() || UI::NotificationPreferences::enabled())
        return fail("Settings notification switch did not sync header bell.");
    notificationBell->click();
    if (!notificationSwitch->isChecked() || !UI::NotificationPreferences::enabled())
        return fail("Header notification bell did not sync settings.");
    notificationDuration->setValue(2);
    if (UI::NotificationPreferences::seconds() != 2)
        return fail("Notification duration was not persisted live.");
    notificationDuration->setValue(6);
    auto *styles = preferences.findChild<QComboBox *>("panelStyleCombo");
    if (!styles || styles->count() != 3 || styles->itemData(0) != "solid" || styles->itemData(1) != "flat" || styles->itemData(2) != "glass")
        return fail("Appearance mode selector missing.");
    {
        QSettings appearanceSettings("PromptModifier2", "PromptModifierApp");
        struct RestorePreferences {
            QSettings &settings;
            QMap<QString, QVariant> values;
            bool glow, filled, glass;
            UI::CanvasWidget *canvas;
            int size = Canvas::NodeVisualGeometry::buttonSize;
            float controlRadius = Canvas::NodeVisualGeometry::controlRadius,
                  frameRadius = Canvas::NodeVisualGeometry::frameRadius;
            ~RestorePreferences() {
                settings.clear();
                for (auto i = values.begin(); i != values.end(); ++i)
                    settings.setValue(i.key(), i.value());
                settings.sync();
                UI::GlassAppearance::load();
                Rendering::NodeAppearance::glowEnabled = glow;
                Rendering::NodeAppearance::filledIcons = filled;
                canvas->setGlassEnabled(glass);
                Canvas::NodeVisualGeometry::buttonSize = size;
                Canvas::NodeVisualGeometry::controlRadius = controlRadius;
                Canvas::NodeVisualGeometry::frameRadius = frameRadius;
                for (const auto &[id, entity] : canvas->getScene().getAllEntities())
                    if (auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity))
                        node->updatePortLayout();
            }
        } restorePreferences{appearanceSettings,
                             {},
                             Rendering::NodeAppearance::glowEnabled,
                             Rendering::NodeAppearance::filledIcons,
                             m_canvasWidget->isGlassEnabled(),
                             m_canvasWidget};
        for (const auto &key : appearanceSettings.allKeys())
            restorePreferences.values.insert(key, appearanceSettings.value(key));
        auto *shimmer = preferences.findChild<QCheckBox *>("glassShimmerEnabled");
        if (!shimmer)
            return fail("Shared shimmer control missing.");
        shimmer->setChecked(false);
        if (UI::GlassAppearance::shimmerEnabled)
            return fail("Shimmer disable did not apply live.");
        UI::SettingsDialog shimmerReopened(this);
        if (shimmerReopened.findChild<QCheckBox *>("glassShimmerEnabled")->isChecked())
            return fail("Shimmer setting did not persist.");
        shimmer->setChecked(true);
        auto *border = preferences.findChild<QCheckBox *>("glassBorderEnabled");
        auto *borderColor = preferences.findChild<QComboBox *>("glassBorderColorCombo");
        if (!border || !borderColor || borderColor->count() != 4)
            return fail("Glass outline controls missing.");
        border->setChecked(false);
        borderColor->setCurrentIndex(2);
        if (UI::GlassAppearance::borderEnabled || UI::GlassAppearance::borderColor != QColor("#233b57"))
            return fail("Glass outline preferences did not apply live.");
        UI::SettingsDialog outlineReopened(this);
        if (outlineReopened.findChild<QCheckBox *>("glassBorderEnabled")->isChecked() ||
            outlineReopened.findChild<QComboBox *>("glassBorderColorCombo")->currentIndex() != 2)
            return fail("Glass outline preferences did not persist.");
        border->setChecked(true);
        borderColor->setCurrentIndex(0);
        auto *glow = preferences.findChild<QCheckBox *>("nodeGlowEnabled");
        auto *icons = preferences.findChild<QComboBox *>("nodeIconStyleCombo");
        if (!glow || !icons || icons->count() != 2)
            return fail("Live appearance controls missing.");
        preferences.findChild<QTabWidget *>()->setCurrentIndex(2);
        preferences.show();
        glow->setChecked(true);
        settleFrames(20);
        auto *categories = preferences.findChild<QListWidget *>("settingsCategoryList");
        if (!categories || categories->count() != 9 || categories->currentRow() != 2)
            return fail("Settings sidebar did not synchronize with Appearance.");
        auto *themeCards = preferences.findChild<QWidget *>("themeComboCards");
        if (!themeCards || themeCards->findChildren<QPushButton *>().size() != 7)
            return fail("Theme option cards missing.");
        auto *sourceTheme = preferences.findChild<QComboBox *>("themeCombo");
        themeCards->findChildren<QPushButton *>().last()->click();
        if (sourceTheme->currentIndex() != 6 || appearanceSettings.value("theme") != "Slate Minimal")
            return fail("Theme card selection did not apply and persist.");
        categories->setCurrentRow(0);
        if (preferences.findChild<QTabWidget *>()->currentIndex() != 0)
            return fail("Settings category navigation failed.");
        categories->setCurrentRow(2);
        const auto savedSettings = appearanceSettings.allKeys();
        QMap<QString, QVariant> beforeRefresh;
        for (const auto &key : savedSettings)
            beforeRefresh.insert(key, appearanceSettings.value(key));
        int refreshSaves = 0;
        const auto refreshConnection =
            connect(&preferences, &UI::SettingsDialog::preferencesChanged, this, [&] { ++refreshSaves; });
        settingsTimer.restart();
        preferences.refreshSettings();
        disconnect(refreshConnection);
        if (qEnvironmentVariableIsSet("PM_RESIZE_BENCHMARK"))
            std::cout << "Preferences refresh: " << settingsTimer.nsecsElapsed() / 1000000.0 << " ms\n";
        if (refreshSaves != 0 || appearanceSettings.allKeys() != savedSettings)
            return fail("Refreshing reused preferences caused a save.");
        int noOpSaves = 0;
        const auto noOpConnection =
            connect(&preferences, &UI::SettingsDialog::preferencesChanged, this, [&] { ++noOpSaves; });
        emit sourceTheme->currentIndexChanged(sourceTheme->currentIndex());
        disconnect(noOpConnection);
        if (noOpSaves != 0)
            return fail("Unchanged preferences triggered persistence/global callbacks.");
        for (auto it = beforeRefresh.begin(); it != beforeRefresh.end(); ++it)
            if (appearanceSettings.value(it.key()) != it.value())
                return fail("Refreshing preferences changed persisted values.");
        const auto checkedImage = glow->grab().toImage();
        int cyanPixels = 0;
        for (int y = glow->height() / 2 - 10; y < glow->height() / 2 + 10; ++y)
            for (int x = 15; x < 53; ++x) {
                const auto color = checkedImage.pixelColor(x, y);
                if (color.green() > 140 && color.blue() > 140 && color.red() < 80)
                    ++cyanPixels;
            }
        preferences.hide();
        if (cyanPixels < 20)
            return fail("Enabled setting switch is not visibly active.");
        glow->setChecked(true);
        glow->setChecked(false);
        icons->setCurrentIndex(1);
        if (Rendering::NodeAppearance::glowEnabled || !Rendering::NodeAppearance::filledIcons ||
            appearanceSettings.value("interface/node_glow").toBool() ||
            appearanceSettings.value("interface/node_icon_style") != "filled")
            return fail("Appearance preferences did not apply immediately.");
        UI::SettingsDialog reopened(this);
        if (reopened.findChild<QCheckBox *>("nodeGlowEnabled")->isChecked() ||
            reopened.findChild<QComboBox *>("nodeIconStyleCombo")->currentIndex() != 1)
            return fail("Appearance preferences did not persist.");
        if (QImage(":/icons/checkbox-check.svg").isNull())
            return fail("Checkbox tick asset missing.");
        auto *sizes = preferences.findChild<QComboBox *>("nodeButtonSizeCombo");
        auto *corners = preferences.findChild<QComboBox *>("nodeButtonRadiusCombo");
        auto *frames = preferences.findChild<QComboBox *>("nodeFrameRadiusCombo");
        if (!sizes || sizes->count() != 3 || !corners || corners->count() != 4 || !frames ||
            frames->count() != 4)
            return fail("Node geometry options missing");
        sizes->setCurrentIndex(2);
        corners->setCurrentIndex(0);
        frames->setCurrentIndex(3);
        if (Canvas::NodeVisualGeometry::buttonSize != 18 || Canvas::NodeVisualGeometry::controlRadius != 0 ||
            Canvas::NodeVisualGeometry::frameRadius != 22)
            return fail("Node geometry options did not apply live");
        UI::SettingsDialog geometryReopened(this);
        if (geometryReopened.findChild<QComboBox *>("nodeButtonSizeCombo")->currentData() != 18 ||
            geometryReopened.findChild<QComboBox *>("nodeFrameRadiusCombo")->currentData() != 22)
            return fail("Node geometry options did not persist");
    }
    return true;
}

} // namespace App
