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

void MainWindow::applyImageResult(const QString &document, quint64 id, int frame, const QString &path,
                                  const QString &token) {
    if (frame < 0 || frame > 1024 || path.isEmpty())
        return;
    if (!m_tabStates.contains(document))
        return;
    if (document == m_activeTabId) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_canvasWidget->getScene().getEntity(id));
        if (!node || node->getProperty("generation_token", "") != token.toStdString())
            return;
        auto outputs = node->getEditorOutputImages();
        if (frame >= int(outputs.size()))
            outputs.resize(frame + 1);
        outputs[frame] = path.toStdString();
        node->setEditorOutputImages(outputs);
        node->setOutputImagePath(path.toStdString());
        if (node->getKind() == Canvas::NodeKind::ImageOutput)
            node->setImagePathA(path.toStdString());
        node->markDirty();
        m_canvasWidget->update();
        return;
    }
    auto &state = m_tabStates[document];
    auto root = QJsonDocument::fromJson(state.data).object();
    auto entities = root["entities"].toArray();
    for (int i = 0; i < entities.size(); ++i) {
        auto entity = entities[i].toObject();
        if (quint64(entity["id"].toInteger()) != id)
            continue;
        auto props = entity["properties"].toObject();
        if (props["generation_token"].toString() != token)
            return;
        auto outputs = entity["editorOutputImages"].toArray();
        while (outputs.size() <= frame)
            outputs.append("");
        outputs[frame] = path;
        entity["editorOutputImages"] = outputs;
        entity["outputImagePath"] = path;
        if (entity["kind"].toInt() == int(Canvas::NodeKind::ImageOutput))
            entity["imagePathA"] = path;
        entities[i] = entity;
        root["entities"] = entities;
        state.data = QJsonDocument(root).toJson(QJsonDocument::Compact);
        state.isModified = true;
        return;
    }
}

QByteArray MainWindow::serializeWorkspace() const {
    QJsonArray tabs;
    for (const auto &tab : m_appHeader->getTabsBar()->tabs()) {
        auto it = m_tabStates.find(tab.id);
        if (it == m_tabStates.end())
            continue;
        QByteArray data = tab.id == m_activeTabId
                              ? Serialization::SceneSerializer::serializeToByteArray(
                                    m_canvasWidget->getScene(), m_canvasWidget->getCamera())
                              : it->second.data;
        if (data.isEmpty()) {
            Canvas::CanvasScene empty;
            Canvas::CanvasCamera camera;
            data = Serialization::SceneSerializer::serializeToByteArray(empty, camera);
        }
        tabs.append(QJsonObject{
            {"id", tab.id}, {"name", it->second.name}, {"filePath",it->second.filePath}, {"canvas", QJsonDocument::fromJson(data).object()}});
    }
    return QJsonDocument(QJsonObject{{"format", "PromptModifier2.Project"},
                                     {"version", 1},
                                     {"activeTabId", m_activeTabId},
                                     {"tabs", tabs}})
        .toJson(QJsonDocument::Indented);
}

void MainWindow::restoreBatchResults() {
    for (const auto &job : Services::BatchImageService::instance().jobs())
        for (const auto &item : job.items)
            if (!item.output.isEmpty())
                applyImageResult(job.document, job.nodeId, item.frame, item.output, job.originToken);
}

void MainWindow::restoreActiveGenerationState() {
    for (const auto &[id, entity] : m_canvasWidget->getScene().getAllEntities()) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        if (!node)
            continue;
        const auto owner = m_activeTabId + ":" + QString::number(id);
        QStringList tasks;
        for (const auto &task : Services::GenerationQueue::instance().tasks())
            if (task.owner == owner) {
                if (!Services::GenerationQueue::terminal(task.state))
                    tasks << task.id;
                if (node->getKind() == Canvas::NodeKind::ImageEditor &&
                    task.generationToken ==
                        QString::fromStdString(node->getProperty("generation_token", "")) &&
                    task.frame >= 0 && task.frame < 64) {
                    const auto state = task.state == Services::TaskState::Completed
                                           ? QString("done")
                                           : Services::GenerationQueue::stateName(task.state).toLower();
                    node->setProperty("frame_status_" + std::to_string(task.frame), state.toStdString());
                    node->setProperty("frame_error_" + std::to_string(task.frame), task.error.toStdString());
                }
            }
        QString batch;
        for (const auto &job : Services::BatchImageService::instance().jobs())
            if (job.document == m_activeTabId && job.nodeId == id) {
                if (!Services::BatchImageService::terminal(job.state))
                    batch = job.id;
                if (job.originToken == QString::fromStdString(node->getProperty("generation_token", "")))
                    for (const auto &item : job.items) {
                        const bool terminal = Services::BatchImageService::terminal(job.state);
                        const std::string state =
                            !item.output.isEmpty()
                                ? "done"
                                : (!terminal ? "queued"
                                             : (job.state.contains("CANCEL") ? "cancelled" : "failed"));
                        node->setProperty("frame_status_" + std::to_string(item.frame), state);
                        node->setProperty("frame_error_" + std::to_string(item.frame),
                                          item.error.toStdString());
                    }
            }
        node->setProperty("active_task_ids", tasks.join(';').toStdString());
        node->setProperty("active_batch_id", batch.toStdString());
        node->setGenerating(!tasks.isEmpty() || !batch.isEmpty());
    }
}

bool MainWindow::verifyNativeWorkspace(QString *error) {
    auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    if (!m_canvasWidget->rendererReady())
        return fail("Direct3D 11 initialization failed.");
    if (!m_canvasWidget->verifyUndoRedoInteractions(error)) return false;
    if(qEnvironmentVariableIsSet("PM_RESIZE_BENCHMARK") && !m_canvasWidget->verifyResizePerformance(error))return false;
    struct RestoreNotifications {
        bool enabled=UI::NotificationPreferences::enabled();int duration=UI::NotificationPreferences::seconds();
        ~RestoreNotifications(){UI::NotificationPreferences::set(enabled,duration);}
    } restoreNotifications;
    UI::NotificationPreferences::set(true,6);
    toggleGenerationPanel(false);
    if(!m_taskPanel->isVisible()||m_historyPanel->isVisible()||m_taskPanel->tabs()->count()!=3)return fail("Task queue must open as a side panel with Queue, Batch and 3D tabs.");
    QMetaObject::invokeMethod(m_taskPanel,"switchPanelRequested");
    if(!m_historyPanel->isVisible()||m_taskPanel->isVisible()||m_historyPanel->tabs()->count()!=2)return fail("History cross-navigation must open Gallery and Statistics panel.");
    if(m_historyPanel->geometry().right()!=m_canvasWidget->width()-9)return fail("History panel is not anchored to canvas right edge.");
    m_historyPanel->tabs()->setCurrentIndex(1);
    m_historyPanel->openDetailedStatistics();
    bool details=false;for(auto* dialog:findChildren<QDialog*>())if(dialog->windowTitle()=="Detailed Generation Statistics & Filters"){details=true;dialog->close();}
    if(!details)return fail("Detailed generation statistics modal missing.");
    const auto panelReview=qEnvironmentVariable("PM_UI_CAPTURE");
    if(!panelReview.isEmpty()) {
        QDir().mkpath(panelReview);m_historyPanel->grab().save(panelReview+"/history-statistics-panel.png");
        m_historyPanel->tabs()->setCurrentIndex(0);m_historyPanel->grab().save(panelReview+"/history-gallery-panel.png");
        toggleGenerationPanel(false);m_taskPanel->grab().save(panelReview+"/task-queue-panel.png");
        m_taskPanel->tabs()->setCurrentIndex(1);m_taskPanel->grab().save(panelReview+"/batch-jobs-panel.png");
        m_taskPanel->tabs()->setCurrentIndex(2);m_taskPanel->grab().save(panelReview+"/3d-models-panel.png");
        toggleGenerationPanel(false);toggleGenerationPanel(true);
    }
    m_historyPanel->tabs()->setCurrentIndex(0);toggleGenerationPanel(true);
    const bool savedGlass = m_canvasWidget->isGlassEnabled();
    struct RestoreStyle { UI::CanvasWidget* canvas; bool enabled; ~RestoreStyle() { canvas->setGlassEnabled(enabled); } } restore{m_canvasWidget,savedGlass};
    auto settleFrames = [](int ms) { QEventLoop loop; QTimer::singleShot(ms,&loop,&QEventLoop::quit); loop.exec(); };
    if(QCoreApplication::arguments().contains("--text-input-only")) {
        QTemporaryDir fixtureDirectory;
        Services::PromptLibrary fixtureLibrary(fixtureDirectory.filePath("library.json"),nullptr,false);
        const auto folder=fixtureLibrary.add("Folder","",{},true);fixtureLibrary.add("Test prompt","Library content",folder);
        UI::PromptLibraryPanel panel(fixtureLibrary,this);panel.show();settleFrames(10);
        auto* explorer=dynamic_cast<UI::CatalogExplorerPage*>(panel.findChild<QWidget*>("promptLibraryExplorer"));explorer->navigate(folder);
        auto* list=explorer->findChild<QTreeWidget*>("catalogContents");
        if(!list || list->topLevelItemCount()!=1)return fail("Text library folder navigation failed.");
        list->setCurrentItem(list->topLevelItem(0));settleFrames(5);
        auto* insert=panel.findChild<QPushButton*>("insertLibraryPrompt");
        if(!insert->isEnabled() || panel.selection!="Library content")return fail("Text library selection/preview failed.");
        panel.findChild<QLineEdit*>("promptLibrarySearch")->setText("not-found");
        if(list->topLevelItemCount()!=0)return fail("Text library search failed.");
        panel.findChild<QLineEdit*>("promptLibrarySearch")->clear();
        explorer->findChild<QPushButton*>("catalogBack")->click();
        if(!explorer->currentFolder().isEmpty())return fail("Text library back navigation failed.");
        const auto review=qEnvironmentVariable("PM_UI_CAPTURE");if(!review.isEmpty())panel.grab().save(review+"/text-prompt-library.png");panel.close();
        UI::SettingsDialog settings(this);auto* speech=settings.findChild<QComboBox*>("speechTranscriptionModel");
        if(!speech || speech->count()!=Services::Models::speech().size()+2 || speech->currentData()!=Services::Models::speechDefault())return fail("Default speech model missing in settings.");
        if(!m_canvasWidget->verifyTextInputInteractions(error))return false;
        return true;
    }
    m_canvasWidget->setGlassEnabled(true);
    settleFrames(600);
    for (QWidget* surface : {static_cast<QWidget*>(m_appHeader), static_cast<QWidget*>(m_leftToolsPanel), static_cast<QWidget*>(m_viewControlsBar),
                             m_bottomNodeDock->getMainDockWidget(), m_bottomNodeDock->getTopPillWidget(), m_canvasStatusHud}) {
        auto* panel=dynamic_cast<UI::ToolPanelSurface*>(surface);
        auto* glass = panel ? ([surface] { for(auto* child:surface->children())if(auto* effect=dynamic_cast<UI::GlassSurfaceEffect*>(child))return effect;return static_cast<UI::GlassSurfaceEffect*>(nullptr); })()
                            : dynamic_cast<UI::GlassSurfaceEffect*>(surface->graphicsEffect());
        if(panel && surface->graphicsEffect())return fail("Tool panel still caches its controls in a graphics effect.");
        if (!glass || (surface->isVisible() && !glass->hasBackdrop()))
            return fail("Qt panel did not receive its Direct3D glass backdrop.");
        if(panel && surface->isVisible()) {
            const auto originalPosition=surface->pos();
            for(int delta:{1,5,11,0}) {
                surface->move(originalPosition+QPoint(0,-delta));
                const auto frame=surface->grab(); // first paint must refresh after movement
                if(frame.isNull() || !glass->hasBackdrop())return fail("Moved tool panel lost its GPU background.");
            }
            const auto review=qEnvironmentVariable("PM_UI_CAPTURE");
            if(!review.isEmpty()) {
                QDir().mkpath(review);
                if(!surface->grab().save(review+"/glass-"+surface->objectName()+".png"))return fail("Tool glass capture failed.");
            }
        }
    }
    if (m_canvasWidget->geometry().top() != m_canvasWidget->geometry().left() ||
        m_appHeader->parentWidget() != m_canvasWidget || m_appHeader->pos() != QPoint(0,0))
        return fail("Canvas does not extend beneath the glass header.");
    auto* headerGlass = dynamic_cast<UI::GlassSurfaceEffect*>(m_appHeader->graphicsEffect());
    if (!headerGlass || headerGlass->cornerRadius != 0.0f || !m_appHeader->property("glassBorderless").toBool())
        return fail("Header glass has an extra rounded frame.");
    const auto* fpsLabel = m_appHeader->findChild<QLabel*>("canvasFpsDisplay");
    if (!fpsLabel || m_canvasWidget->getCurrentFps() < 0 ||
        fpsLabel->text() != QString("%1 FPS").arg(qRound(m_canvasWidget->getCurrentFps())))
        return fail(QString("Header FPS mismatch: value=%1 label=%2 visible=%3 minimized=%4").arg(m_canvasWidget->getCurrentFps()).arg(fpsLabel ? fpsLabel->text() : "missing").arg(m_canvasWidget->isVisible()).arg(isMinimized()));
    if (m_canvasWidget->glassReadbackBytes()==0 || fpsLabel->toolTip().isEmpty())
        return fail("Glass staging capture or FPS diagnostics missing.");
    qInfo("Glass: %.1f FPS, worst %.2f ms, capture %.2f ms, %llu bytes/frame",m_canvasWidget->getCurrentFps(),m_canvasWidget->worstFrameTimeMs(),m_canvasWidget->glassCaptureTimeMs(),static_cast<unsigned long long>(m_canvasWidget->glassReadbackBytes()));
    m_canvasWidget->setGlassEnabled(false);
    settleFrames(600);
    if (headerGlass->isEnabled() || headerGlass->hasBackdrop())return fail("Flat header still runs a glass effect.");
    for(auto* surface:{static_cast<QWidget*>(m_leftToolsPanel),static_cast<QWidget*>(m_viewControlsBar),m_bottomNodeDock->getMainDockWidget(),m_bottomNodeDock->getTopPillWidget()}) {
        UI::GlassSurfaceEffect* backing=nullptr;
        for(auto* child:surface->children())if(auto* effect=dynamic_cast<UI::GlassSurfaceEffect*>(child))backing=effect;
        if(!backing || backing->cornerRadius!=10 || !backing->hasBackdrop() || surface->graphicsEffect())return fail("Flat panel lost unified GPU edges/radius.");
        const auto original=surface->pos();surface->move(original+QPoint(0,-3));surface->grab();surface->move(original);surface->grab();
        const auto review=qEnvironmentVariable("PM_UI_CAPTURE");
        if(!review.isEmpty())surface->grab().save(review+"/flat-"+surface->objectName()+".png");
    }
    qInfo("Flat: %.1f FPS, worst %.2f ms, capture %.2f ms",m_canvasWidget->getCurrentFps(),m_canvasWidget->worstFrameTimeMs(),m_canvasWidget->glassCaptureTimeMs());
    // Exercise the production GPU path, not only the standalone Qt fallback.
    while(m_notifications->count())m_notifications->findChild<QPushButton*>("toastClose")->click();
    settleFrames(300);
    activateWindow();QApplication::setActiveWindow(this);
    m_notifications->showNotification("GPU notification - first card","success");
    m_notifications->showNotification("Second card below the first","info");
    for(bool glass:{true,false}) {
        m_canvasWidget->setGlassEnabled(glass);settleFrames(400);
        const auto frames=m_notifications->gpuOverlays();
        if(m_notifications->isVisible() || frames.size()!=2 || frames[0].content.isNull())
            return fail("Production notification GPU frames missing or Qt overlay is still visible.");
        const auto image=m_canvasWidget->captureGpuFrame();
        if(image.isNull())return fail("GPU notification frame readback failed.");
        int brightPixels=0;
        const auto& bounds=frames[0].rect;
        for(int y=int(bounds.y)+12;y<int(bounds.bottom())-8;++y)
            for(int x=int(bounds.x)+12;x<int(bounds.right())-35;++x) {
                const auto pixel=image.pixelColor(x,y);
                if(pixel.red()>150 && pixel.green()>150 && pixel.blue()>150)++brightPixels;
            }
        if(brightPixels<20)return fail("Notification text was not drawn into the GPU frame.");
        const auto review=qEnvironmentVariable("PM_UI_CAPTURE");
        if(!review.isEmpty()) {
            QDir().mkpath(review);
            if(!image.save(review+(glass?"/notifications-glass.png":"/notifications-flat.png")))
                return fail("GPU notification screenshot failed.");
        }
    }
    while(m_notifications->count())m_notifications->findChild<QPushButton*>("toastClose")->click();
    settleFrames(300);
    if(!m_notifications->gpuOverlays().empty())return fail("Completed notification animations leave GPU frames behind.");
    QElapsedTimer settingsTimer;settingsTimer.start();
    UI::SettingsDialog preferences(this);
    if(qEnvironmentVariableIsSet("PM_RESIZE_BENCHMARK"))
        std::cout<<"Preferences construction: "<<settingsTimer.nsecsElapsed()/1000000.0<<" ms\n";
    if(preferences.findChildren<QKeySequenceEdit*>().size()!=0)return fail("Hidden shortcut editor was built eagerly.");
    if(preferences.findChild<QWidget*>("defaultTextModelCards")->findChildren<QPushButton*>().size()!=0)return fail("Hidden model cards were built eagerly.");
    auto* notificationSwitch=preferences.findChild<QCheckBox*>("notificationsEnabled");
    auto* notificationDuration=preferences.findChild<QSlider*>("notificationDurationSeconds");
    auto* notificationBell=m_appHeader->findChild<QPushButton*>("notificationsToggleButton");
    if(!notificationSwitch || !notificationDuration || !notificationBell)return fail("Notification controls missing.");
    notificationSwitch->setChecked(false);
    if(notificationBell->isChecked() || UI::NotificationPreferences::enabled())return fail("Settings notification switch did not sync header bell.");
    notificationBell->click();
    if(!notificationSwitch->isChecked() || !UI::NotificationPreferences::enabled())return fail("Header notification bell did not sync settings.");
    notificationDuration->setValue(2);
    if(UI::NotificationPreferences::seconds()!=2)return fail("Notification duration was not persisted live.");
    notificationDuration->setValue(6);
    auto* styles=preferences.findChild<QComboBox*>("panelStyleCombo");
    if (!styles || styles->count()!=2 || styles->itemData(0)!="flat" || styles->itemData(1)!="glass")
        return fail("Appearance mode selector missing.");
    {
        QSettings appearanceSettings("PromptModifier2","PromptModifierApp");
        struct RestorePreferences {
            QSettings& settings;QMap<QString,QVariant> values;bool glow,filled,glass;UI::CanvasWidget* canvas;int size=Canvas::NodeVisualGeometry::buttonSize;float controlRadius=Canvas::NodeVisualGeometry::controlRadius,frameRadius=Canvas::NodeVisualGeometry::frameRadius;
            ~RestorePreferences(){settings.clear();for(auto i=values.begin();i!=values.end();++i)settings.setValue(i.key(),i.value());settings.sync();UI::GlassAppearance::load();Rendering::NodeAppearance::glowEnabled=glow;Rendering::NodeAppearance::filledIcons=filled;canvas->setGlassEnabled(glass);Canvas::NodeVisualGeometry::buttonSize=size;Canvas::NodeVisualGeometry::controlRadius=controlRadius;Canvas::NodeVisualGeometry::frameRadius=frameRadius;for(const auto& [id,entity]:canvas->getScene().getAllEntities())if(auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity))node->updatePortLayout();}
        } restorePreferences{appearanceSettings,{},Rendering::NodeAppearance::glowEnabled,Rendering::NodeAppearance::filledIcons,m_canvasWidget->isGlassEnabled(),m_canvasWidget};
        for(const auto& key:appearanceSettings.allKeys())restorePreferences.values.insert(key,appearanceSettings.value(key));
        auto* shimmer=preferences.findChild<QCheckBox*>("glassShimmerEnabled");
        if(!shimmer)return fail("Shared shimmer control missing.");
        shimmer->setChecked(false);
        if(UI::GlassAppearance::shimmerEnabled)return fail("Shimmer disable did not apply live.");
        UI::SettingsDialog shimmerReopened(this);
        if(shimmerReopened.findChild<QCheckBox*>("glassShimmerEnabled")->isChecked())return fail("Shimmer setting did not persist.");
        shimmer->setChecked(true);
        auto* border=preferences.findChild<QCheckBox*>("glassBorderEnabled");
        auto* borderColor=preferences.findChild<QComboBox*>("glassBorderColorCombo");
        if(!border || !borderColor || borderColor->count()!=4)return fail("Glass outline controls missing.");
        border->setChecked(false);borderColor->setCurrentIndex(2);
        if(UI::GlassAppearance::borderEnabled || UI::GlassAppearance::borderColor!=QColor("#233b57"))return fail("Glass outline preferences did not apply live.");
        UI::SettingsDialog outlineReopened(this);
        if(outlineReopened.findChild<QCheckBox*>("glassBorderEnabled")->isChecked() || outlineReopened.findChild<QComboBox*>("glassBorderColorCombo")->currentIndex()!=2)return fail("Glass outline preferences did not persist.");
        border->setChecked(true);borderColor->setCurrentIndex(0);
        auto* glow=preferences.findChild<QCheckBox*>("nodeGlowEnabled");
        auto* icons=preferences.findChild<QComboBox*>("nodeIconStyleCombo");
        if(!glow || !icons || icons->count()!=2)return fail("Live appearance controls missing.");
        preferences.findChild<QTabWidget*>()->setCurrentIndex(1);preferences.show();glow->setChecked(true);settleFrames(20);
        auto* categories=preferences.findChild<QListWidget*>("settingsCategoryList");
        if(!categories || categories->count()!=8 || categories->currentRow()!=1)return fail("Settings sidebar did not synchronize with Appearance.");
        auto* themeCards=preferences.findChild<QWidget*>("themeComboCards");
        if(!themeCards || themeCards->findChildren<QPushButton*>().size()!=7)return fail("Theme option cards missing.");
        auto* sourceTheme=preferences.findChild<QComboBox*>("themeCombo");
        themeCards->findChildren<QPushButton*>().last()->click();
        if(sourceTheme->currentIndex()!=6 || appearanceSettings.value("theme")!="Slate Minimal")return fail("Theme card selection did not apply and persist.");
        categories->setCurrentRow(0);if(preferences.findChild<QTabWidget*>()->currentIndex()!=0)return fail("Settings category navigation failed.");
        categories->setCurrentRow(1);
        const auto savedSettings=appearanceSettings.allKeys();
        QMap<QString,QVariant> beforeRefresh;
        for(const auto& key:savedSettings)beforeRefresh.insert(key,appearanceSettings.value(key));
        int refreshSaves=0;
        const auto refreshConnection=connect(&preferences,&UI::SettingsDialog::preferencesChanged,this,[&]{++refreshSaves;});
        settingsTimer.restart();preferences.refreshSettings();disconnect(refreshConnection);
        if(qEnvironmentVariableIsSet("PM_RESIZE_BENCHMARK"))
            std::cout<<"Preferences refresh: "<<settingsTimer.nsecsElapsed()/1000000.0<<" ms\n";
        if(refreshSaves!=0 || appearanceSettings.allKeys()!=savedSettings)return fail("Refreshing reused preferences caused a save.");
        for(auto it=beforeRefresh.begin();it!=beforeRefresh.end();++it)
            if(appearanceSettings.value(it.key())!=it.value())return fail("Refreshing preferences changed persisted values.");
        const auto checkedImage=glow->grab().toImage();int cyanPixels=0;
        for(int y=glow->height()/2-10;y<glow->height()/2+10;++y)for(int x=15;x<53;++x) {
            const auto color=checkedImage.pixelColor(x,y);if(color.green()>140 && color.blue()>140 && color.red()<80)++cyanPixels;
        }
        preferences.hide();
        if(cyanPixels<20)return fail("Enabled setting switch is not visibly active.");
        glow->setChecked(true);glow->setChecked(false);icons->setCurrentIndex(1);
        if(Rendering::NodeAppearance::glowEnabled || !Rendering::NodeAppearance::filledIcons || appearanceSettings.value("interface/node_glow").toBool() || appearanceSettings.value("interface/node_icon_style")!="filled")return fail("Appearance preferences did not apply immediately.");
        UI::SettingsDialog reopened(this);
        if(reopened.findChild<QCheckBox*>("nodeGlowEnabled")->isChecked() || reopened.findChild<QComboBox*>("nodeIconStyleCombo")->currentIndex()!=1)return fail("Appearance preferences did not persist.");
        if(QImage(":/icons/checkbox-check.svg").isNull())return fail("Checkbox tick asset missing.");
        auto* sizes=preferences.findChild<QComboBox*>("nodeButtonSizeCombo");
        auto* corners=preferences.findChild<QComboBox*>("nodeButtonRadiusCombo");
        auto* frames=preferences.findChild<QComboBox*>("nodeFrameRadiusCombo");
        if(!sizes || sizes->count()!=3 || !corners || corners->count()!=4 || !frames || frames->count()!=4)return fail("Node geometry options missing");
        sizes->setCurrentIndex(2);corners->setCurrentIndex(0);frames->setCurrentIndex(3);
        if(Canvas::NodeVisualGeometry::buttonSize!=18 || Canvas::NodeVisualGeometry::controlRadius!=0 || Canvas::NodeVisualGeometry::frameRadius!=22)return fail("Node geometry options did not apply live");
        UI::SettingsDialog geometryReopened(this);
        if(geometryReopened.findChild<QComboBox*>("nodeButtonSizeCombo")->currentData()!=18 || geometryReopened.findChild<QComboBox*>("nodeFrameRadiusCombo")->currentData()!=22)return fail("Node geometry options did not persist");

    }
    m_canvasWidget->setGlassEnabled(false);
    UI::GlassMenu flatMenu;
    flatMenu.setStyleSheet("QMenu { background: transparent; }");
    m_canvasWidget->applyGlassSurface(&flatMenu);
    flatMenu.resize(120,100); flatMenu.show(); settleFrames(30);
    if (flatMenu.grab().toImage().pixelColor(60,80).alpha()!=255)
        return fail("New menu in flat mode remains transparent.");
    flatMenu.hide();
    m_canvasWidget->setGlassEnabled(true);
    settleFrames(30);
    {
        auto* button=m_bottomNodeDock->getMainDockWidget()->findChild<QPushButton*>("catalogToggle");
        auto* action=findChild<QAction*>("toggleCatalogAction");
        if(!button || !button->isCheckable() || !action || !action->shortcuts().contains(QKeySequence("Ctrl+Space")))return fail("Catalog toggle/default shortcut missing.");
        button->click();settleFrames(30);
        const auto opened=m_catalogModal;
        if(!opened || !opened->isVisible() || !button->isChecked())return fail("Catalog button did not show checked reusable catalog.");
        const auto catalogReview=qEnvironmentVariable("PM_UI_CAPTURE");
        if(!catalogReview.isEmpty())opened->grab().save(catalogReview+"/catalog-window.png");
        button->click();settleFrames(10);
        if(opened->isVisible() || button->isChecked())return fail("Catalog button did not hide catalog.");
        action->trigger();settleFrames(30);
        if(m_catalogModal!=opened || !opened->isVisible() || !button->isChecked())return fail("Catalog shortcut action recreated window.");
        QApplication::setActiveWindow(opened);opened->activateWindow();
        auto* search=opened->findChild<QLineEdit*>();if(search)search->setFocus();settleFrames(10);
        QKeyEvent catalogKey(QEvent::KeyPress,Qt::Key_Space,Qt::ControlModifier);
        QApplication::sendEvent(search?static_cast<QWidget*>(search):opened.data(),&catalogKey);settleFrames(20);
        if(opened->isVisible() || button->isChecked())return fail("Ctrl+Space in catalog did not hide it.");
        QApplication::setActiveWindow(this);m_canvasWidget->setFocus();
        QKeyEvent canvasKey(QEvent::KeyPress,Qt::Key_Space,Qt::ControlModifier);
        QApplication::sendEvent(m_canvasWidget,&canvasKey);settleFrames(20);
        if(!opened->isVisible() || !button->isChecked())return fail("Ctrl+Space on canvas did not reopen catalog.");
        opened->findChild<QPushButton*>("dialogClose")->click();settleFrames(10);
        if(opened->isVisible() || button->isChecked())return fail("Catalog title close did not reset toggle.");
    }
    {
        if(Services::Models::images().size()!=7 || Services::Models::normalize("gemini-3-pro-image-preview")!="gemini-3-pro-image" || Services::Models::resolutions("gemini-3.1-flash-lite-image")!=QStringList{"1K"})return fail("Current model catalog/capabilities invalid.");
        std::vector<UI::GenerationOption> options;
        for(const auto& model:Services::Models::images())options.push_back({model.id,model.label,model.description,model.badge});
        UI::GenerationOptionPanel panel("Выбор модели генерации",options,"gemini-nano-banana-2.1",false,m_canvasWidget);
        m_canvasWidget->applyGlassSurface(&panel,10);panel.place(mapToGlobal(QPoint(450,500)));panel.show();settleFrames(30);
        const auto choices=panel.findChildren<QPushButton*>("generationChoice");
        if(choices.size()!=7 || !choices.first()->isChecked() || choices.first()->height()<100)return fail("Large model panel cards missing/current model not indicated.");
        const auto groups=panel.findChildren<QLabel*>("generationProviderGroup");
        if(groups.size()!=2 || groups[0]->x()>=groups[1]->x() || choices[0]->x()>=choices[4]->x())return fail("Model providers are not in separate columns.");
        const auto review=qEnvironmentVariable("PM_UI_CAPTURE");if(!review.isEmpty())panel.grab().save(review+"/image-model-panel.png");
        choices[1]->click();if(panel.selection!="gemini-3-pro-image" || panel.result()!=QDialog::Accepted)return fail("Model card did not select exact API ID.");
        std::vector<UI::GenerationOption> ratios;for(const auto& ratio:Services::Models::ratios("gemini-nano-banana-2.1"))ratios.push_back({ratio,ratio,"Формат изображения",{}});
        UI::GenerationOptionPanel ratioPanel("Соотношение сторон",ratios,"1:1",true,m_canvasWidget);m_canvasWidget->applyGlassSurface(&ratioPanel,10);ratioPanel.place(mapToGlobal(QPoint(450,500)));ratioPanel.show();settleFrames(20);
        if(!review.isEmpty())ratioPanel.grab().save(review+"/image-ratio-panel.png");ratioPanel.reject();
    }
    UI::CatalogModal catalog(this);
    UI::PromptLibraryDialog library(QString(),[](QString){},this);
    for(QDialog* dialog:{static_cast<QDialog*>(&catalog),static_cast<QDialog*>(&library)})
        if(!dialog->windowFlags().testFlag(Qt::FramelessWindowHint) || !dialog->findChild<QWidget*>("DialogTitleBar"))
            return fail("Catalog/library custom title bar missing.");
    auto* tabs=catalog.findChild<QTabWidget*>();
    auto* next=catalog.findChild<QPushButton*>("nextCatalogTab");
    auto* previous=catalog.findChild<QPushButton*>("previousCatalogTab");
    if(!tabs || !next || !previous || next->width()<40 || previous->width()<40) return fail("Catalog tab arrows missing.");
    next->click();
    if(tabs->currentIndex()!=1 || !previous->isEnabled()) return fail("Catalog tab navigation failed.");
    previous->click();
    m_quickSearchOverlay->showAt(mapToGlobal(QPoint(100,160)),{0,0});
    QEventLoop settle;
    QTimer::singleShot(80,&settle,&QEventLoop::quit); settle.exec();
    auto* results=m_quickSearchOverlay->findChild<QListWidget*>("quickSearchResults");
    if(m_quickSearchOverlay->size()!=QSize(320,480)) return fail("Quick search must stay 320 x 480.");
    if(!results || results->count()<20 || results->verticalScrollBar()->maximum()<=0 ||
        results->horizontalScrollBar()->maximum()!=0 || results->viewMode()!=QListView::ListMode ||
        results->horizontalScrollBarPolicy()!=Qt::ScrollBarAlwaysOff || results->verticalScrollBarPolicy()!=Qt::ScrollBarAlwaysOff)
        return fail("Quick search must be a vertical list with hidden scrollbars.");
    if(results->visualItemRect(results->item(0)).height()<=56)
        return fail("Quick search descriptions must wrap into multiple lines.");
    auto* search=m_quickSearchOverlay->findChild<QLineEdit*>();
    if(!search) return fail("Quick search input missing.");
    search->setText("ComfyUI Workflow");
    if(results->count()!=1 || m_quickSearchOverlay->size()!=QSize(320,480))
        return fail("Filtering resized the fixed quick search window.");
    search->clear();
    settleFrames(30);
    results->scrollToItem(results->item(results->count()-1));
    if(results->verticalScrollBar()->value()<=0) return fail("Quick search vertical scrolling failed.");
    auto* dragHeader=m_quickSearchOverlay->findChild<QLabel*>("quickSearchDragHeader");
    if(!dragHeader) return fail("Quick search drag header missing.");
    const QPoint beforeMove=m_quickSearchOverlay->pos();
    const QPoint start=dragHeader->mapToGlobal(QPoint(12,8));
    QMouseEvent press(QEvent::MouseButtonPress,QPointF(12,8),QPointF(start),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(dragHeader,&press);
    QMouseEvent motion(QEvent::MouseMove,QPointF(12,8),QPointF(start-QPoint(20,20)),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(dragHeader,&motion);
    QMouseEvent release(QEvent::MouseButtonRelease,QPointF(12,8),QPointF(start-QPoint(20,20)),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(dragHeader,&release);
    if(m_quickSearchOverlay->pos()==beforeMove) return fail("Quick search title drag did not move the popup.");
    m_quickSearchOverlay->close();
    // Test the capture completion path with synthetic pixels, leaving the user's
    // clipboard and desktop untouched by the smoke test.
    {
        auto backup=std::make_unique<QMimeData>();
        if(const auto* clipboardBefore=QApplication::clipboard()->mimeData())
            for(const auto& format:clipboardBefore->formats()) backup->setData(format,clipboardBefore->data(format));
        const auto restoreClipboard=qScopeGuard([&]{QApplication::clipboard()->setMimeData(backup.release());});
        QImage screenshot(80,60,QImage::Format_ARGB32); screenshot.fill(QColor(20,80,150));
        auto& captureScene=m_canvasWidget->getScene();
        const auto count=captureScene.getAllEntities().size();
        hide();
        const bool copiedQuietly=addCapturedImage(screenshot,false);
        QCoreApplication::sendPostedEvents(QCoreApplication::instance(),Services::Notifications::eventType());
        const bool remainedHidden=!isVisible();
        show();
        if(!copiedQuietly || !remainedHidden || captureScene.getAllEntities().size()!=count)
            return fail("Clipboard-only screenshot restored the app or inserted a node.");
        if(!addCapturedImage(screenshot) || captureScene.getAllEntities().size()!=count+1)
            return fail("Screenshot was not added to the canvas.");
        bool found=false;
        for(const auto& [id,entity]:captureScene.getAllEntities()) {
            auto viewer=std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
            if(viewer && viewer->getKind()==Canvas::NodeKind::ImageViewer && viewer->getTitle()=="Скриншот области") {
                const QImage saved(QString::fromStdString(viewer->getImagePathA()));
                found=saved.size()==screenshot.size() && saved.pixelColor(0,0)==screenshot.pixelColor(0,0);
            }
        }
        if(!found || QApplication::clipboard()->image().size()!=screenshot.size() || m_standaloneEditor)
            return fail("Screenshot viewer/original clipboard route failed or opened an editor.");
        m_canvasWidget->getCommandHistory().undo();
        if(captureScene.getAllEntities().size()!=count) return fail("Screenshot insertion cannot be undone.");
        auto* settingsButton=m_appHeader->findChild<QPushButton*>("settingsButton");
        auto* editorButton=m_appHeader->findChild<QPushButton*>("openImageEditorButton");
        auto* captureButton=m_appHeader->findChild<QPushButton*>("screenCaptureButton");
        if(!settingsButton || !editorButton || !captureButton || editorButton->text().isEmpty() || captureButton->text().isEmpty()
           || settingsButton->geometry().right()>=editorButton->x() || editorButton->geometry().right()>=captureButton->x())
            return fail("Labeled capture/editor header buttons are not to the right of settings.");
#ifdef _WIN32
        class PinVisibilityProbe final : public QObject {
        public:
            int transitions=0;
            bool eventFilter(QObject*,QEvent* event) override {
                if(event->type()==QEvent::Hide || event->type()==QEvent::Show)++transitions;
                return false;
            }
        };
        auto verifyPin=[&](QWidget* window,auto toggle,auto state) {
            PinVisibilityProbe probe;window->installEventFilter(&probe);
            const auto handle=window->winId();const auto rect=window->geometry();const auto visible=window->isVisible();
            const auto windowState=window->windowState();const auto foreground=GetForegroundWindow();
            bool valid=true;
            for(bool pinned:{true,false,true,false}) {
                toggle(pinned);settleFrames(10);
                const bool nativePinned=(GetWindowLongPtr(reinterpret_cast<HWND>(window->winId()),GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;
                valid=valid && state()==pinned && nativePinned==pinned && window->winId()==handle
                    && window->geometry()==rect && window->isVisible()==visible && window->windowState()==windowState
                    && GetForegroundWindow()==foreground && probe.transitions==0;
            }
            window->removeEventFilter(&probe);return valid;
        };
        auto* mainPin=m_appHeader->findChild<QPushButton*>("mainWindowPinButton");
        if(!mainPin || !verifyPin(this,[&](bool pinned){if(mainPin->isChecked()!=pinned)mainPin->click();},[&]{return isAlwaysOnTop() && mainPin->isChecked();}))return fail("Header PIN recreated, hid, moved or activated the main window.");
        if(auto* trayPin=m_trayManager->findChild<QAction*>("trayAlwaysOnTop")) {
            if(!verifyPin(this,[&](bool pinned){trayPin->setChecked(pinned);},[&]{return isAlwaysOnTop() && mainPin->isChecked();}))return fail("Tray PIN did not seamlessly synchronize main window/header.");
        }
        MSG hotkey{}; hotkey.message=WM_HOTKEY; hotkey.wParam=CaptureHotkeyId; qintptr result=0;
        if(!nativeEvent("windows_generic_MSG",&hotkey,&result)) return fail("Global screenshot hotkey message not handled.");
        if(!isVisible())return fail("Region screenshot hid Prompt Modifier.");
        QApplication::processEvents();
        if(!m_regionCaptureInProgress || !m_regionCapture) return fail("Hotkey did not start header capture.");
        emit m_regionCapture->captureCancelled();
        if(m_regionCaptureInProgress || !isVisible()) return fail("Cancelled capture did not restore app windows.");
        if(m_regionCapture->parentWidget())return fail("Screenshot overlay is owned by the main window.");
        auto* hubButton=m_appHeader->findChild<QPushButton*>("clipboardHubButton");if(!hubButton)return fail("Clipboard hub header button missing.");
        hide();hubButton->click();settleFrames(40);
        if(!m_clipboardHub || !m_clipboardHub->isVisible() || m_clipboardHub->parentWidget() || m_clipboardHub->isModal() || isVisible())return fail("Clipboard HUB is not independent from canvas window.");
        auto* hubPin=m_clipboardHub->findChild<QPushButton*>("clipboardPinToggle");
        if(!hubPin)return fail("Clipboard PIN missing from title bar.");
        const bool savedHubPin=m_clipboardHub->isAlwaysOnTop();
        const auto restoreHubPin=qScopeGuard([&]{m_clipboardHub->setAlwaysOnTop(savedHubPin,false);});
        m_clipboardHub->setCompactMode(false,false);
        if(!verifyPin(m_clipboardHub,[&](bool pinned){m_clipboardHub->setAlwaysOnTop(pinned,false);},[&]{return m_clipboardHub->isAlwaysOnTop() && hubPin->isChecked();}))return fail("Full Clipboard HUB PIN blinked or changed focus/geometry.");
        QMimeData hubText;hubText.setText("Hub filtering fixture");m_clipboardHistory->ingest(&hubText);settleFrames(20);
        auto* hubList=m_clipboardHub->findChild<QTreeWidget*>("clipboardHistoryList");auto* hubType=m_clipboardHub->findChild<QComboBox*>("clipboardType");
        if(!hubList || !hubType || hubType->count()!=3 || hubList->topLevelItemCount()!=1)return fail("Clipboard HUB history and type filters missing.");
        auto* fullTextItem=hubList->topLevelItem(0)->child(0);if(!fullTextItem)return fail("Full Clipboard HUB entry missing.");
        const auto* groupHeading=hubList->topLevelItem(0);
        if(groupHeading->text(0).isEmpty() || !groupHeading->isFirstColumnSpanned() || fullTextItem->text(1)!=hubText.text() || hubList->columnWidth(1)<150 || hubList->columnWidth(2)>130)return fail("Full HUB group/content collapsed or action column stretched.");
        const int beforeFullCopy=m_clipboardHistory->entries().size();emit hubList->itemClicked(fullTextItem,0);settleFrames(10);
        if(QApplication::clipboard()->text()!=hubText.text() || m_clipboardHistory->entries().size()!=beforeFullCopy)return fail("Full HUB item click did not copy without duplicate.");
        const auto textId=fullTextItem->data(0,Qt::UserRole).toString();
        auto rowButton=[&](const char* object,const QString& id)->QPushButton*{for(auto* button:m_clipboardHub->findChildren<QPushButton*>(object))if(button->property("entryId")==id && button->isVisible())return button;return nullptr;};
        auto* entryCopy=rowButton("clipboardEntryCopy",textId);auto* entryPin=rowButton("clipboardEntryPin",textId);
        if(!entryCopy || !entryPin || !rowButton("clipboardEntryDelete",textId))return fail("Full HUB per-record actions missing.");
        entryCopy->click();entryPin->click();settleFrames(10);entryPin=rowButton("clipboardEntryPin",textId);
        if(!entryPin || !entryPin->isChecked() || !m_clipboardHistory->entries().first().toObject()["pinned"].toBool())return fail("HUB per-entry pin did not persist.");
        if(hubList->topLevelItem(0)->text(0)!="Закреплённые" || !hubList->topLevelItem(0)->isFirstColumnSpanned())return fail("Pinned group heading missing.");
        if(!qEnvironmentVariable("PM_UI_CAPTURE").isEmpty()){QDir().mkpath(qEnvironmentVariable("PM_UI_CAPTURE"));m_clipboardHub->grab().save(qEnvironmentVariable("PM_UI_CAPTURE")+"/clipboard-hub-pinned.png");}
        entryPin->click();settleFrames(10);
        if(m_clipboardHistory->entries().first().toObject()["pinned"].toBool())return fail("HUB per-entry unpin failed.");
        QMimeData removable;removable.setText("HUB delete action fixture");m_clipboardHistory->ingest(&removable);settleFrames(10);
        const auto removableId=m_clipboardHistory->entries().last().toObject()["id"].toString();auto* entryDelete=rowButton("clipboardEntryDelete",removableId);
        if(!entryDelete)return fail("HUB delete icon missing.");entryDelete->click();settleFrames(10);
        if(m_clipboardHistory->entries().size()!=beforeFullCopy)return fail("HUB delete icon did not remove record.");
        auto* retentionCount=m_clipboardHub->findChild<QSlider*>("clipboardRetentionCount");auto* retentionDays=m_clipboardHub->findChild<QSlider*>("clipboardRetentionDays");
        if(!retentionCount || !retentionDays || retentionCount->minimum()!=50 || retentionCount->maximum()!=500 || retentionDays->minimum()!=1 || retentionDays->maximum()!=7 || !m_clipboardHub->findChild<QPushButton*>("clipboardClearAll"))return fail("HUB retention controls missing or ranges wrong.");
        auto* settingsToggle=m_clipboardHub->findChild<QPushButton*>("clipboardSettingsToggle");auto* retentionPanel=m_clipboardHub->findChild<QWidget*>("clipboardRetention");
        if(!settingsToggle || !retentionPanel || !settingsToggle->isVisible() || !retentionPanel->isHidden())return fail("HUB header settings toggle missing or panel not initially hidden.");
        settingsToggle->click();settleFrames(10);if(!retentionPanel->isVisible())return fail("HUB settings toggle did not reveal panel.");
        retentionCount->setValue(50);retentionDays->setValue(1);
        if(!m_clipboardHub->findChild<QLabel*>("clipboardRetentionCountValue")->text().contains("50") || !m_clipboardHub->findChild<QLabel*>("clipboardRetentionDaysValue")->text().contains("1"))return fail("HUB retention slider value labels out of sync.");m_clipboardHub->findChild<QPushButton*>("clipboardRetentionApply")->click();
        if(m_clipboardHistory->maxEntries()!=50 || m_clipboardHistory->maxDays()!=1)return fail("HUB retention settings not applied.");
        settingsToggle->click();settleFrames(10);if(!retentionPanel->isHidden())return fail("HUB settings toggle did not hide panel.");
        const auto hubReview=qEnvironmentVariable("PM_UI_CAPTURE");
        if(!hubReview.isEmpty()){QDir().mkpath(hubReview);if(!m_clipboardHub->grab().save(hubReview+"/clipboard-hub.png"))return fail("Clipboard HUB capture failed.");}
        if(!hubReview.isEmpty()){settingsToggle->click();settleFrames(10);m_clipboardHub->grab().save(hubReview+"/clipboard-hub-settings.png");settingsToggle->click();}
        {
            auto* detailTabs=m_clipboardHub->findChild<QTabWidget*>("clipboardDetailTabs");
            auto* promptTree=m_clipboardHub->findChild<QTreeWidget*>("clipboardPromptLibrary");
            auto* promptSearch=m_clipboardHub->findChild<QLineEdit*>("clipboardPromptSearch");
            auto* promptPreview=m_clipboardHub->findChild<QPlainTextEdit*>("clipboardPromptPreview");
            auto* promptCopy=m_clipboardHub->findChild<QPushButton*>("clipboardPromptCopy");
            if(!detailTabs || detailTabs->count()!=2 || !promptTree || !promptSearch || !promptPreview || !promptCopy)return fail("HUB preview/library tabs missing.");
            auto& promptLibrary=Services::PromptLibrary::instance();
            const auto folder=promptLibrary.add("HUB folder fixture",{},QString(),true);
            const auto prompt=promptLibrary.add("HUB prompt fixture","Shared catalog prompt",folder);
            const auto cleanup=qScopeGuard([&]{promptSearch->clear();detailTabs->setCurrentIndex(0);promptLibrary.remove(folder);});
            if(folder.isEmpty() || prompt.isEmpty())return fail("Cannot create HUB library fixture.");
            detailTabs->setCurrentIndex(1);promptSearch->setText("Shared catalog prompt");settleFrames(10);
            QTreeWidgetItem* promptRow=nullptr;for(QTreeWidgetItemIterator it(promptTree);*it;++it)if((*it)->data(0,Qt::UserRole)==prompt)promptRow=*it;
            if(!promptRow || !promptRow->parent() || promptRow->isHidden() || promptRow->parent()->isHidden() || !promptRow->parent()->isExpanded())return fail("HUB nested prompt search did not retain folder hierarchy.");
            promptTree->setCurrentItem(promptRow);
            if(promptPreview->toPlainText()!="Shared catalog prompt" || !promptCopy->isEnabled())return fail("HUB prompt selection preview missing.");
            promptLibrary.update(prompt,"HUB prompt fixture","Updated shared catalog prompt");settleFrames(10);
            if(promptPreview->toPlainText()!="Updated shared catalog prompt")return fail("HUB library did not refresh shared catalog edits.");
            if(!hubReview.isEmpty())m_clipboardHub->grab().save(hubReview+"/clipboard-hub-library.png");
            detailTabs->setCurrentIndex(0);
            if(!m_clipboardHub->findChild<QPlainTextEdit*>("clipboardTextPreview")->isVisible())return fail("HUB preview tab did not restore history preview.");
        }
        Services::ClipboardHistory systemClipboardFixture(m_testSessionDirectory->filePath("SystemClipboardFixture"),true);
        const QString nativeText="Native Windows clipboard monitoring fixture";
        const SIZE_T nativeBytes=(nativeText.size()+1)*sizeof(wchar_t);const HGLOBAL nativeMemory=GlobalAlloc(GMEM_MOVEABLE,nativeBytes);
        if(!nativeMemory)return fail("Native clipboard fixture allocation failed.");
        auto* nativeBuffer=GlobalLock(nativeMemory);if(!nativeBuffer){GlobalFree(nativeMemory);return fail("Native clipboard fixture lock failed.");}
        memcpy(nativeBuffer,nativeText.utf16(),nativeBytes);GlobalUnlock(nativeMemory);
        if(!OpenClipboard(nullptr)){GlobalFree(nativeMemory);return fail("Native clipboard fixture could not open clipboard.");}
        EmptyClipboard();const bool nativeCopied=SetClipboardData(CF_UNICODETEXT,nativeMemory)!=nullptr;CloseClipboard();
        if(!nativeCopied){GlobalFree(nativeMemory);return fail("Native clipboard fixture copy failed.");}
        settleFrames(80);
        if(systemClipboardFixture.entries().isEmpty() || systemClipboardFixture.entries().last().toObject()["text"]!=nativeText)return fail("Windows system clipboard notification was not captured.");

        hubType->setCurrentIndex(2);if(hubList->topLevelItemCount()!=0)return fail("Clipboard image filter includes text.");
        hubType->setCurrentIndex(1);if(hubList->topLevelItemCount()!=1)return fail("Clipboard text filter drops text.");
        const auto fullHubGeometry=m_clipboardHub->geometry();
        auto* compactToggle=m_clipboardHub->findChild<QPushButton*>("clipboardCompactToggle");
        if(!compactToggle || !m_clipboardHub->findChild<QWidget*>("DialogTitleBar")->isAncestorOf(compactToggle))return fail("Clipboard compact toggle missing from title bar.");
        m_clipboardHub->setCompactMode(true,false);settleFrames(20);
        if(!m_clipboardHub->isCompactMode() || m_clipboardHub->width()>500 || m_clipboardHub->height()>600 || !m_clipboardHub->findChild<QLineEdit*>("clipboardSearch")->isHidden() || !hubList->isHeaderHidden() || hubList->topLevelItemCount()!=1)return fail("Mini HUB is not a compact flat list with type filter.");
        if(!hubPin->isVisible() || !verifyPin(m_clipboardHub,[&](bool pinned){m_clipboardHub->setAlwaysOnTop(pinned,false);},[&]{return m_clipboardHub->isAlwaysOnTop() && hubPin->isChecked();}))return fail("Mini Clipboard HUB PIN failed seamless toggle.");
        const int countBeforeActivation=m_clipboardHistory->entries().size();
        emit hubList->itemClicked(hubList->topLevelItem(0),0);settleFrames(20);
        if(QApplication::clipboard()->text()!=hubText.text() || m_clipboardHistory->entries().size()!=countBeforeActivation)return fail("Mini HUB activation did not restore text without a duplicate.");
        QImage miniImage(480,320,QImage::Format_ARGB32);miniImage.fill(QColor(19,75,143));QMimeData miniImageData;miniImageData.setImageData(miniImage);m_clipboardHistory->ingest(&miniImageData);hubType->setCurrentIndex(2);settleFrames(20);
        if(hubList->topLevelItemCount()!=1)return fail("Mini HUB image filter missing saved original.");
        const int imageCount=m_clipboardHistory->entries().size();hubList->setCurrentItem(hubList->topLevelItem(0));
        QKeyEvent activateImage(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);QApplication::sendEvent(hubList,&activateImage);settleFrames(20);
        if(QApplication::clipboard()->image().size()!=miniImage.size() || m_clipboardHistory->entries().size()!=imageCount)return fail("Mini HUB keyboard activation changed image resolution or duplicated history.");
        const auto miniReview=qEnvironmentVariable("PM_UI_CAPTURE");if(!miniReview.isEmpty() && !m_clipboardHub->grab().save(miniReview+"/clipboard-hub-mini.png"))return fail("Mini HUB capture failed.");
        m_clipboardHub->setCompactMode(false,false);
        if(!hubReview.isEmpty()){hubType->setCurrentIndex(2);settleFrames(10);m_clipboardHub->grab().save(hubReview+"/clipboard-hub-images.png");}
        hubType->setCurrentIndex(1);
        settleFrames(10);
        if(hubList->columnWidth(1)<150 || hubList->columnWidth(2)>130 || hubList->topLevelItem(0)->text(0).isEmpty())return fail("HUB column/group layout collapsed after mini mode.");
        if(m_clipboardHub->geometry()!=fullHubGeometry || m_clipboardHub->findChild<QLineEdit*>("clipboardSearch")->isHidden())return fail("Full HUB layout/geometry was not restored after mini mode.");
        m_clipboardHub->hide();show();
        if(m_trayManager->isTrayAvailable() && !m_trayManager->findChild<QAction*>("trayClipboardHub"))return fail("Clipboard HUB tray entry missing.");
        MSG hubHotkey{};hubHotkey.message=WM_HOTKEY;hubHotkey.wParam=ClipboardHotkeyId;
        if(!nativeEvent("windows_generic_MSG",&hubHotkey,&result))return fail("Clipboard global hotkey not handled.");
        settleFrames(20);if(!m_clipboardHub->isVisible())return fail("Clipboard hotkey did not show HUB.");m_clipboardHub->hide();

        if(m_trayManager->isTrayAvailable() && !m_trayManager->findChild<QAction*>("trayScreenCapture"))return fail("Tray screenshot action missing.");
        {
            const auto mainGeometry=geometry();
            const auto oldCursor=QCursor::pos();
            const auto restoreCursor=qScopeGuard([&]{QCursor::setPos(oldCursor);});
            QuickCanvas::CaptureOverlayWidget edgeCapture;
            QImage desktopFixture(size(),QImage::Format_ARGB32);desktopFixture.fill(QColor(20,40,60));
            edgeCapture.startCapture(desktopFixture,mainGeometry);settleFrames(30);
            const QPoint from(2,height()/2),to(160,height()/2+80);
            QCursor::setPos(edgeCapture.mapToGlobal(from));
            QMouseEvent hover(QEvent::MouseMove,QPointF(from),QPointF(edgeCapture.mapToGlobal(from)),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(&edgeCapture,&hover);
            if(edgeCapture.cursor().shape()!=Qt::SizeAllCursor)return fail("Main window resize filter changed screenshot cursor over its border.");
            POINT nativeCursor{};
            if(GetCursorPos(&nativeCursor)) {
                const auto hit=WindowFromPoint(nativeCursor);
                const auto captureHwnd=reinterpret_cast<HWND>(edgeCapture.winId());
                if(hit!=captureHwnd && !IsChild(captureHwnd,hit))return fail("Screenshot surface did not intercept desktop border hit testing.");
            } else {
                qWarning("SKIP: native cursor hit check; Windows input desktop is unavailable (error %lu)",GetLastError());
            }
            auto dragEvent=[&](QEvent::Type type,QPoint point,Qt::MouseButtons buttons){
                QMouseEvent event(type,QPointF(point),QPointF(edgeCapture.mapToGlobal(point)),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,buttons,Qt::NoModifier);
                QApplication::sendEvent(&edgeCapture,&event);
            };
            dragEvent(QEvent::MouseButtonPress,from,Qt::LeftButton);
            dragEvent(QEvent::MouseMove,to,Qt::LeftButton);
            dragEvent(QEvent::MouseButtonRelease,to,Qt::NoButton);
            if(edgeCapture.selection()!=QRect(from,to).normalized() || geometry()!=mainGeometry)
                return fail("Drawing capture across main window border resized the underlying window.");
            edgeCapture.findChild<QPushButton*>("captureCancel")->click();settleFrames(20);
        }
        QWidget foreground;foreground.resize(320,180);foreground.setWindowTitle("Capture foreground fixture");
        hide();foreground.show();foreground.raise();foreground.activateWindow();settleFrames(80);
        SetForegroundWindow(reinterpret_cast<HWND>(foreground.winId()));settleFrames(40);
        // Windows may refuse programmatic activation when the desktop host owns
        // the last input. Preserve whichever window is actually foreground.
        const HWND preceding=GetForegroundWindow();
        startRegionScreenshot();
        QImage fixture(800,600,QImage::Format_ARGB32);fixture.fill(QColor(20,40,60));
        m_regionCapture->startCapture(fixture,QRect(0,0,800,600));settleFrames(40);
        auto selectFixture=[&]{
            for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                const QPoint point=type==QEvent::MouseButtonPress?QPoint(40,40):QPoint(200,160);
                QMouseEvent event(type,QPointF(point),QPointF(m_regionCapture->mapToGlobal(point)),Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(m_regionCapture,&event);
            }
        };
        ++m_captureRequestCounter; // The fixture replaces the delayed desktop capture.
        selectFixture();
        const auto originalCapture=m_regionCapture->resultImage();
        const int beforeCaptureHistory=m_clipboardHistory->entries().size();
        const auto clipboardBeforeCapture=QApplication::clipboard()->text();
        m_regionCapture->findChild<QPushButton*>("captureHistory")->click();settleFrames(20);
        const auto savedCapture=m_clipboardHistory->entries().last().toObject();
        if(!m_regionCapture->isVisible() || !m_regionCaptureInProgress || isVisible() || m_clipboardHistory->entries().size()!=beforeCaptureHistory+1 || QImage(m_clipboardHistory->filePath(savedCapture))!=originalCapture || QApplication::clipboard()->text()!=clipboardBeforeCapture)return fail("Screenshot history action lost original pixels, closed capture, raised main window or changed system clipboard.");
        Services::ClipboardHistory persistedCapture(m_testSessionDirectory->filePath("ClipboardHub"),false);
        if(persistedCapture.entries().size()!=m_clipboardHistory->entries().size())return fail("Screenshot not persisted in Clipboard HUB history.");
        m_regionCapture->findChild<QPushButton*>("captureClipboardHub")->click();settleFrames(20);
        if(!m_captureClipboardHub || !m_captureClipboardHub->isVisible() || !m_captureClipboardHub->isCompactMode() || !m_regionCapture->isVisible() || isVisible())return fail("Screenshot did not open independent mini HUB without closing capture.");
        auto* hubToggle=m_regionCapture->findChild<QPushButton*>("captureClipboardHub");
        if(!hubToggle->isChecked())return fail("Screenshot HUB toggle did not become active.");
        hubToggle->click();settleFrames(10);
        if(m_captureClipboardHub->isVisible() || hubToggle->isChecked() || !m_regionCapture->isVisible())return fail("Screenshot HUB toggle did not hide companion independently.");
        hubToggle->click();settleFrames(10);
        if(!m_captureClipboardHub->isVisible() || !hubToggle->isChecked())return fail("Screenshot HUB toggle did not reopen companion.");
        const auto selectionGlobal=QRect(m_regionCapture->mapToGlobal(m_regionCapture->selection().topLeft()),m_regionCapture->selection().size());
        if(m_captureClipboardHub->geometry().left()<=selectionGlobal.right() || !m_regionCapture->geometry().contains(m_captureClipboardHub->geometry()))return fail("Screenshot mini HUB not placed beside frame within screen.");
        if(m_regionCapture->resultImage()!=originalCapture)return fail("Mini HUB UI leaked into exported screenshot.");
        auto* bottomActions=m_regionCapture->findChild<QWidget*>("captureToolbar");auto* drawingTools=m_regionCapture->findChild<QWidget*>("captureDrawingToolbar");
        auto noPanelOverlap=[&]{
            const QRect actions(bottomActions->mapToGlobal(QPoint()),bottomActions->size()),drawing(drawingTools->mapToGlobal(QPoint()),drawingTools->size());
            return !actions.intersects(drawing) && !m_captureClipboardHub->geometry().intersects(actions) && !m_captureClipboardHub->geometry().intersects(drawing);
        };
        if(!bottomActions || !drawingTools || !noPanelOverlap())return fail("Native screenshot panels and HUB overlap.");
        for(bool resize:{false,true}) {
            const auto area=m_regionCapture->selection();const QPoint from=resize?QPoint(area.right(),area.center().y()):area.center(),to=from+QPoint(16,8);
            auto mouse=[&](QEvent::Type type,QPoint point,Qt::MouseButtons buttons){QMouseEvent event(type,QPointF(point),QPointF(m_regionCapture->mapToGlobal(point)),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,buttons,Qt::NoModifier);QApplication::sendEvent(m_regionCapture,&event);};
            mouse(QEvent::MouseButtonPress,from,Qt::LeftButton);
            const auto oldHub=m_captureClipboardHub->geometry(),oldTools=drawingTools->geometry(),oldActions=bottomActions->geometry();
            settleFrames(55);const auto fading=m_regionCapture->property("capturePanelOpacity").toReal();
            if(fading<=0 || fading>=1)return fail("Capture panels did not fade through intermediate opacity.");
            settleFrames(120);if(m_captureClipboardHub->isVisible())return fail("HUB not hidden after fade at frame move/resize.");
            if(!hubToggle->isChecked())return fail("Temporary frame-drag fade reset HUB toggle.");
            mouse(QEvent::MouseMove,to,Qt::LeftButton);
            if(m_captureClipboardHub->isVisible() || m_captureClipboardHub->geometry()!=oldHub || drawingTools->geometry()!=oldTools || bottomActions->geometry()!=oldActions)return fail("Panels moved before frame release.");
            mouse(QEvent::MouseButtonRelease,to,Qt::NoButton);settleFrames(220);
            if(!m_captureClipboardHub->isVisible() || !noPanelOverlap())return fail("HUB not restored without overlapping panels after frame drag.");
            m_regionCapture->findChild<QPushButton*>("captureUndo")->click();
        }
        if(m_regionCapture->resultImage()!=originalCapture)return fail("Frame drag/undo changed capture pixels.");
        m_captureClipboardHub->findChild<QPushButton*>("dialogClose")->click();settleFrames(10);
        if(m_captureClipboardHub->isVisible() || !m_regionCapture->isVisible())return fail("Closing companion HUB also closed screenshot.");
        if(hubToggle->isChecked())return fail("Closing companion HUB left screenshot toggle active.");
        m_regionCapture->findChild<QPushButton*>("captureClipboardHub")->click();settleFrames(10);
        Services::ClipboardHistory screenshotWatch(m_testSessionDirectory->filePath("ScreenshotSingleCopyFixture"),true);
        m_regionCapture->findChild<QPushButton*>("captureCopy")->click();settleFrames(40);
        if(screenshotWatch.entries().size()!=1 || QImage(screenshotWatch.filePath(screenshotWatch.entries().first().toObject()))!=originalCapture)return fail("Screenshot copy made duplicate history entries or changed pixels.");
        QMetaObject::invokeMethod(QApplication::clipboard(),"dataChanged",Qt::QueuedConnection);settleFrames(10);
        if(screenshotWatch.entries().size()!=1)return fail("Repeated Windows clipboard notification duplicated screenshot.");
        if(m_captureClipboardHub->isVisible())return fail("Companion HUB stayed over desktop after screenshot completed.");
        if(isVisible() || GetForegroundWindow()!=preceding || m_regionCaptureInProgress)return fail(QString("Clipboard capture foreground: visible=%1 busy=%2 expected=%3 actual=%4").arg(isVisible()).arg(m_regionCaptureInProgress).arg(quintptr(preceding)).arg(quintptr(GetForegroundWindow())));
        startRegionScreenshot();m_regionCapture->startCapture(fixture,QRect(0,0,800,600));settleFrames(40);
        m_regionCapture->findChild<QPushButton*>("captureCancel")->click();settleFrames(40);
        if(isVisible() || GetForegroundWindow()!=preceding || m_regionCaptureInProgress)return fail("Cancelled capture raised the application or stole previous foreground.");
        startRegionScreenshot();m_regionCapture->startCapture(fixture,QRect(0,0,800,600));selectFixture();
        const bool captureOwnsForeground=GetForegroundWindow()==reinterpret_cast<HWND>(m_regionCapture->winId());
        m_regionCapture->findChild<QPushButton*>("captureSend")->click();settleFrames(40);
        if(!isVisible() || (captureOwnsForeground && GetForegroundWindow()!=reinterpret_cast<HWND>(winId())))return fail("Send-to-canvas capture did not activate Prompt Modifier.");
        m_canvasWidget->getCommandHistory().undo();foreground.hide();

#endif

    }
    {
        auto output=Canvas::NodeFactory::createImageOutputNode(m_canvasWidget->getScene().generateId(),20,30);
        m_canvasWidget->getScene().addEntity(output);m_canvasWidget->getScene().bringToFront(output->getId());
        const auto camera=m_canvasWidget->getCamera();
        m_canvasWidget->getCamera().frameRect(output->getBounds(),m_canvasWidget->width(),m_canvasWidget->height());
        const Canvas::ImageOutputLayout layout(*output);
        auto click=[&](int id) {
            const auto local=layout.control(id).center();const auto bounds=output->getBounds();
            const auto screen=m_canvasWidget->getCamera().worldToScreen(bounds.x+float(local.x()),bounds.y+float(local.y()),m_canvasWidget->width(),m_canvasWidget->height());
            const QPointF point(screen.x,screen.y);
            for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,point,QPointF(m_canvasWidget->mapToGlobal(point.toPoint())),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(m_canvasWidget,&event);
            }
        };
        click(11);if(output->getAspectRatio()!="16:9")return fail("Output quick ratio did not update node.");
        click(22);if(output->getResolution()!="2K")return fail("Output quick resolution did not update node.");
        const bool download=output->isAutoDownload(),batch=output->isBatchApiMode();
        click(3);if(output->isAutoDownload()==download || output->isBatchApiMode()!=batch)return fail("Output download switch changed wrong option.");
        click(4);if(output->isBatchApiMode()==batch || output->getHoveredEditorControl()!=4)return fail("Output batch switch/hover missing.");
        const auto model=output->getModel();output->setModel("gemini-3.1-flash-lite-image");output->setResolution("1K");click(23);
        if(output->getResolution()!="1K")return fail("Output quick resolution bypassed model limits.");
        output->setModel(model);output->setHoveredEditorControl(-1);m_canvasWidget->update();settleFrames(40);
        const auto review=qEnvironmentVariable("PM_UI_CAPTURE");if(!review.isEmpty())m_canvasWidget->grab().save(review+"/image-output-node.png");
        m_canvasWidget->getScene().removeEntity(output->getId());m_canvasWidget->getCamera()=camera;
    }
    const QString original = m_activeTabId;
    auto node = Canvas::NodeFactory::createImageEditorNode(m_canvasWidget->getScene().generateId(), 20, 30);
    node->setEditorOutputImages({"fixture-frame.png"});
    // Resize through the base interface, as undo/restore code can do.
    std::shared_ptr<Canvas::CanvasEntity> resizedEntity = node;
    resizedEntity->setSize(640, 900);
    m_canvasWidget->getScene().addEntity(node);
    {
        const auto camera=m_canvasWidget->getCamera();
        node->setSize(1040,700);m_canvasWidget->getScene().bringToFront(node->getId());
        m_canvasWidget->getCamera().frameRect(node->getBounds(),m_canvasWidget->width(),m_canvasWidget->height());
        const Canvas::ImageEditorLayout layout(*node);
        auto clickControl=[&](int id) {
            const auto local=layout.control(id).center();const auto bounds=node->getBounds();
            const auto screen=m_canvasWidget->getCamera().worldToScreen(bounds.x+float(local.x()),bounds.y+float(local.y()),m_canvasWidget->width(),m_canvasWidget->height());
            const QPointF point(screen.x,screen.y);
            for(auto type:{QEvent::MouseMove,QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent event(type,point,QPointF(m_canvasWidget->mapToGlobal(point.toPoint())),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                QApplication::sendEvent(m_canvasWidget,&event);
            }
        };
        clickControl(13);if(node->getAspectRatio()!="4:3")return fail("Editor ratio button did not update node.");
        clickControl(22);if(node->getResolution()!="2K")return fail("Editor resolution button did not update node.");
        const bool download=node->isAutoDownload();clickControl(3);if(node->isAutoDownload()==download)return fail("Editor download card did not toggle.");
        if(node->getHoveredEditorControl()!=3)return fail("Editor hover does not follow visible control.");
        const auto model=node->getModel();node->setModel("gemini-3.1-flash-lite-image");node->setResolution("1K");clickControl(23);
        if(node->getResolution()!="1K")return fail("Editor accepted unsupported quick resolution.");
        node->setModel(model);node->setHoveredEditorControl(-1);node->setSize(640,900);m_canvasWidget->getCamera()=camera;
    }
    onTabAdded();
    onTabAdded();
    const auto bytes = serializeWorkspace();
    if (QJsonDocument::fromJson(bytes).object()["tabs"].toArray().size() != 3)
        return fail("Workspace dropped tabs.");
    if (!loadWorkspace(bytes) || m_tabStates.size() != 3)
        return fail("Workspace reload failed.");
    onTabSwitched(original);
    auto restored =
        std::dynamic_pointer_cast<Canvas::NodeEntity>(m_canvasWidget->getScene().getEntity(node->getId()));
    if (!restored || restored->getEditorOutputImages().size() != 1)
        return fail("Editor frame lost in project reload.");
    if (restored->getBounds().width != 640 || restored->getBounds().height != 900)
        return fail("Saved node size was not restored.");
    auto checkSockets = [&](const auto& ports, bool output) {
        const auto& bounds = restored->getBounds();
        for (size_t i = 0; i < ports.size(); ++i) {
            const auto& port = ports[i];
            const float expectedX = bounds.x + (output ? bounds.width-Canvas::NodeVisualGeometry::frameInset : Canvas::NodeVisualGeometry::frameInset);
            const float expectedY = bounds.y + port.localPos.y;
            const auto point = restored->getPortWorldPosition(port.id);
            if (std::abs(point.x - expectedX) > 0.01f ||
                std::abs(point.y - expectedY) > 0.01f ||
                restored->hitTestPort(point.x, point.y, 0) != restored->findPort(port.id)) return false;
        }
        return true;
    };
    if (!checkSockets(restored->getInputPorts(), false) || !checkSockets(restored->getOutputPorts(), true))
        return fail("Restored sockets do not match saved node dimensions.");
    const auto before = serializeWorkspace();
    if (loadWorkspace("{\"format\":\"PromptModifier2.Project\",\"version\":1,\"tabs\":[{}]}"))
        return fail("Invalid project accepted.");
    if (before != serializeWorkspace())
        return fail("Invalid project modified live workspace.");
    UI::TaskQueueModal queue(this);
    queue.refreshTasks();
    UI::HistoryModal history(this);
    UI::ImageEditorSettingsDialog editorSettings(restored, this);
    UI::HelpModal help(this);
    const auto captureDirectory=qEnvironmentVariable("PM_UI_CAPTURE");
    if(!captureDirectory.isEmpty() && !QDir().mkpath(captureDirectory))return fail("Cannot create UI review directory.");
    int dialogNumber=0;
    for(QDialog* dialog:{static_cast<QDialog*>(&help),static_cast<QDialog*>(&preferences),static_cast<QDialog*>(&history),static_cast<QDialog*>(&queue),static_cast<QDialog*>(&catalog),static_cast<QDialog*>(&library),static_cast<QDialog*>(&editorSettings)}) {
        if(!dialog->windowFlags().testFlag(Qt::FramelessWindowHint) || !dialog->findChild<QWidget*>("DialogTitleBar") || dialog->property("designSystem")!="midnight-cyan")return fail("Unified dialog design/chrome missing.");
        auto* close=dialog->findChild<QPushButton*>("dialogClose");
        if(!close || close->size()!=QSize(UI::HeaderAppearance::size(),UI::HeaderAppearance::size()) || close->icon().isNull() || close->cursor().shape()!=Qt::PointingHandCursor || close->property("role")!="danger")return fail("Dialog close action has inconsistent design.");
        dialog->show();settleFrames(20);
        const auto surface=dialog->grab();
        const auto background=surface.toImage().pixelColor(qRound(dialog->width()*.5*surface.devicePixelRatio()),qRound((dialog->height()-6)*surface.devicePixelRatio()));
        if(qAbs(background.red()-13)>3 || qAbs(background.green()-23)>3 || qAbs(background.blue()-37)>3)return fail("Dialog background lost its opaque design surface: "+dialog->windowTitle());
        const auto titleSurface=dialog->findChild<QWidget*>("DialogTitleBar")->grab();
        const auto titleBackground=titleSurface.toImage().pixelColor(qRound(5*titleSurface.devicePixelRatio()),qRound(30*titleSurface.devicePixelRatio()));
        if(titleBackground!=background)return fail("Dialog title background differs from its outer frame: "+dialog->windowTitle());
        if(!captureDirectory.isEmpty()) {
            dialog->show();settleFrames(80);
            if(!dialog->grab().save(captureDirectory+QString("/dialog-%1.png").arg(++dialogNumber)))return fail("Dialog capture failed.");

        }
        dialog->hide();
    }
    UI::AppHeader designHeader;
    designHeader.getTabsBar()->setTabs({{"one","Default Canvas",false},{"two","New Canvas",false}},"one");
    designHeader.show();
    for(int width:{1440,940,1440}) {
        designHeader.resize(width,designHeader.sizeHint().height());settleFrames(30);
        if(designHeader.width()!=width)return fail("Header layout prevented resizing to requested width.");
        auto* gear=designHeader.findChild<QPushButton*>("settingsButton");
        if(!gear || gear->width()!=gear->height() || gear->size()!=QSize(UI::HeaderAppearance::size(),UI::HeaderAppearance::size()) || gear->iconSize().width()!=gear->iconSize().height())return fail("Settings gear/button is not square.");
        for(auto* widget:designHeader.findChildren<QWidget*>()) if(auto* row=dynamic_cast<UI::HeaderActionRow*>(widget)) {
            const auto passes=row->layoutPasses();settleFrames(30);
            if(row->layoutPasses()-passes>4)return fail("Header overflow keeps relaying out while idle.");
            const auto buttons=row->findChildren<QPushButton*>(QString(),Qt::FindDirectChildrenOnly);
            for(auto* button:buttons)if(!button->isHidden() && (button->x()<0 || button->geometry().right()>=row->width()))return fail(QString("Header control outside row at %1px: %2").arg(width).arg(button->toolTip()));
        }
        if(!captureDirectory.isEmpty() && !designHeader.grab().save(captureDirectory+QString("/header-%1.png").arg(width)))return fail("Header capture failed.");
    }
    // Rebuild while visible: newly created scroll-area children used to stay hidden,
    // collapsing the entire tab strip after Ctrl+T.
    auto* liveTabs=designHeader.getTabsBar();
    auto verifyLiveTabs=[&](int count) {
        settleFrames(30);
        const auto items=liveTabs->findChildren<QWidget*>("TabItemWidget");
        auto* scroll=liveTabs->findChild<QScrollArea*>("canvasTabsScroll");
        if(items.size()!=count || !scroll || scroll->viewport()->width()<70)return false;
        for(auto* item:items)if(!item->isVisible() || item->width()<40)return false;
        return liveTabs->width()>=124;
    };
    liveTabs->addTab("three","Third Canvas");
    if(!verifyLiveTabs(3))return fail("Adding a canvas hid the live tab strip.");
    liveTabs->renameTab("three","Renamed Canvas With A Longer Title");
    if(!verifyLiveTabs(3))return fail("Renaming a canvas collapsed the live tab strip.");
    liveTabs->removeTab("two");
    if(!verifyLiveTabs(2))return fail("Closing a canvas hid remaining tabs.");
    liveTabs->removeTab("one");
    auto* lastTabClose=liveTabs->findChild<QPushButton*>("canvasTabCloseButton");
    if(!verifyLiveTabs(1) || !lastTabClose || !lastTabClose->isVisible() || lastTabClose->isEnabled())return fail("Last canvas tab must retain its disabled close icon.");
    liveTabs->addTab("one","Default Canvas");
    if(!captureDirectory.isEmpty() && !designHeader.grab().save(captureDirectory+"/header-live-tabs.png"))return fail("Live tabs capture failed.");
    if(!captureDirectory.isEmpty() && !m_leftToolsPanel->grab().save(captureDirectory+"/left-tools.png"))return fail("Canvas tools capture failed.");
    for(auto* button:m_leftToolsPanel->findChildren<QPushButton*>())
        if(button->size()!=QSize(28,28) || button->iconSize()!=QSize(14,14) || !m_leftToolsPanel->rect().contains(button->geometry()))return fail(QString("Compact tool geometry: panel %1x%2, button %3,%4 %5x%6, icon %7x%8.").arg(m_leftToolsPanel->width()).arg(m_leftToolsPanel->height()).arg(button->x()).arg(button->y()).arg(button->width()).arg(button->height()).arg(button->iconSize().width()).arg(button->iconSize().height()));
    int queueOpens=0;
    connect(&designHeader,&UI::AppHeader::taskQueueRequested,&designHeader,[&]{++queueOpens;});
    auto* generation=designHeader.findChild<QPushButton*>("generationModule");
    auto* batch=designHeader.findChild<QPushButton*>("batchModule");
    if(!generation || !batch || generation->width()<200 || batch->width()<200)return fail("Generation cards were compressed.");
    generation->click();batch->click();
    if(queueOpens!=2)return fail("Generation/Batch cards do not open queue.");
    QPushButton* statusToggle=nullptr;
    for(auto* button:designHeader.findChildren<QPushButton*>())if(button->toolTip()=="Toggle Queue & Batch Status Line")statusToggle=button;
    if(!statusToggle || statusToggle->parentWidget()==generation->parentWidget())return fail("Hidden status row cannot be reopened.");
    statusToggle->click();statusToggle->click();
    designHeader.hide();
    if(!captureDirectory.isEmpty()) {
        const bool logsVisible=m_debugConsolePanel->isVisible();
        m_debugConsolePanel->show();repositionOverlayPanels();settleFrames(40);
        if(!m_debugConsolePanel->grab().save(captureDirectory+"/system-logs.png"))return fail("System logs capture failed.");
        m_debugConsolePanel->setVisible(logsVisible);
    }

    const auto previewRoot = QCoreApplication::applicationDirPath();
    QImage fixture(128, 96, QImage::Format_RGB32);
    fixture.fill(QColor(28, 120, 160));
    const auto fixturePath = previewRoot + "/editor-preview-fixture.png";
    if (!fixture.save(fixturePath))
        return fail("Preview fixture write failed.");
    restored->setEditorInputImages(std::vector<std::string>(25, fixturePath.toStdString()));
    restored->setEditorInputImagesB({fixturePath.toStdString()});
    restored->setSequenceMode(true);
    restored->setSequenceFrameCount(64);
    restored->setEditorRangeEnd(64);
    restored->setEditorOutputImages(std::vector<std::string>(64, fixturePath.toStdString()));
    Canvas::EditorCanvasPaging::turn(*restored, false, 1);
    Canvas::EditorCanvasPaging::turn(*restored, true, 1);
    Rendering::NodeUiRenderer preview;
    if (!preview.renderNodeImage(*restored).save(previewRoot + "/editor-canvas-page2.png"))
        return fail("Editor canvas rendering failed.");
    restored->setProperty("editor_source_bank", "B");
    if (!preview.renderNodeImage(*restored).save(previewRoot + "/editor-canvas-source-b.png"))
        return fail("Editor B rendering failed.");
    if (!m_trayManager)
        return fail("TrayManager not initialized.");
    QIcon iconCheck(":/icons/icon.png");
    if (iconCheck.isNull())
        return fail("Application icon resource :/icons/icon.png missing.");
    QIcon trayCheck(":/icons/tray-icon.png");
    if (trayCheck.isNull())
        return fail("Tray icon resource :/icons/tray-icon.png missing.");
    // Exercise the real timer connection and a fresh MainWindow startup with the same
    // session file. Smoke tests use a temporary directory, never the user's session.
    QSettings timerSettings("PromptModifier2","PromptModifierApp");
    struct RestoreInterval {
        QSettings& settings; bool existed; QVariant value; MainWindow* window;
        ~RestoreInterval() {
            if(existed) settings.setValue("autosave_interval_minutes",value);
            else settings.remove("autosave_interval_minutes");
            settings.sync(); window->reloadAutosaveSettings();
        }
    } restoreInterval{timerSettings,timerSettings.contains("autosave_interval_minutes"),timerSettings.value("autosave_interval_minutes"),this};
    timerSettings.setValue("autosave_interval_minutes",3);
    reloadAutosaveSettings();
    if(m_autosaveTimer.interval()!=180000 || !m_autosaveTimer.isActive())
        return fail("Configured autosave interval does not control the timer.");
    auto* interval=preferences.findChild<QSlider*>("autosaveIntervalMinutes");
    if(!interval || interval->minimum()!=1 || interval->maximum()!=60)
        return fail("Autosave interval must be expressed in minutes.");
    onTabAdded(); onTabRenamed(m_activeTabId,QString::fromUtf8("Сохранённый холст"));
    auto savedNode=Canvas::NodeFactory::createTextInputNode(m_canvasWidget->getScene().generateId(),37,91,"Before timer");
    m_canvasWidget->getScene().addEntity(savedNode);
    m_canvasWidget->getCamera().setPosition(123,456);
    m_canvasWidget->getCamera().setZoom(2.5f);
    m_projectPath="saved-project.pmpx";
    m_tabStates[m_activeTabId].filePath="saved-canvas.pmcx";
    savedNode->setContentText("Recovered by timer / текст");
    m_autosaveTimer.start(20); settleFrames(120); m_autosaveTimer.stop();
    QFile snapshot(m_sessionPath);
    if(!snapshot.open(QIODevice::ReadOnly) || !snapshot.readAll().contains("Recovered by timer"))
        return fail("Autosave timer did not write current state.");
    snapshot.close();
    {
        MainWindow restarted(nullptr,m_sessionPath);
        const auto recovered=std::dynamic_pointer_cast<Canvas::NodeEntity>(restarted.m_canvasWidget->getScene().getEntity(savedNode->getId()));
        const auto camera=restarted.m_canvasWidget->getCamera().getPosition();
        if(restarted.m_tabStates.size()!=m_tabStates.size() || restarted.m_activeTabId!=m_activeTabId ||
           restarted.m_projectPath!=m_projectPath || restarted.m_tabStates[m_activeTabId].filePath!="saved-canvas.pmcx" ||
           restarted.m_tabStates[m_activeTabId].name!=m_tabStates[m_activeTabId].name ||
           !recovered || recovered->getContentText()!=savedNode->getContentText() ||
           camera.x!=123 || camera.y!=456 || std::abs(restarted.m_canvasWidget->getCamera().getZoom()-2.5f)>0.001f)
            return fail("Fresh startup lost tabs, text, camera or document paths.");
    }
    QTemporaryDir damagedDirectory;
    const QString damagedPath=damagedDirectory.filePath("session.pmpx");
    QFile damaged(damagedPath);
    if(!damaged.open(QIODevice::WriteOnly) || damaged.write("broken snapshot")<0)
        return fail("Cannot write damaged session fixture.");
    damaged.close();
    {
        MainWindow recovery(nullptr,damagedPath);
        if(QDir(damagedDirectory.path()).entryList({"session.pmpx.corrupt-*"},QDir::Files).size()!=1 ||
           !recovery.saveSession())
            return fail("Damaged session was not preserved before replacement.");
    }
    return true;
}

bool MainWindow::loadWorkspace(const QByteArray &data) {
    const auto root = QJsonDocument::fromJson(data).object();
    if (root["format"].toString() != "PromptModifier2.Project" || root["version"].toInt() != 1 ||
        !root["tabs"].isArray())
        return false;
    const auto tabs = root["tabs"].toArray();
    if (tabs.isEmpty() || tabs.size() > 500)
        return false;
    std::unordered_map<QString, TabState> states;
    std::vector<UI::ProjectTab> ui;
    for (const auto &value : tabs) {
        const auto tab = value.toObject();
        const auto id = tab["id"].toString();
        const auto name = tab["name"].toString();
        if (id.isEmpty() || states.contains(id) || !tab["canvas"].isObject())
            return false;
        const auto bytes = QJsonDocument(tab["canvas"].toObject()).toJson(QJsonDocument::Compact);
        Canvas::CanvasScene validation;
        Canvas::CanvasCamera camera;
        if (!Serialization::SceneSerializer::deserializeFromByteArray(bytes, validation, camera))
            return false;
        states[id] = TabState{id, name, tab["filePath"].toString(), bytes, false};
        ui.push_back({id, name, false});
    }
    QString active = root["activeTabId"].toString();
    if (!states.contains(active))
        active = ui.front().id;
    Services::GraphExecutionEngine::instance().cancelExecution();
    m_tabStates = std::move(states);
    m_activeTabId = active;
    m_canvasWidget->setDocumentId(active);
    m_appHeader->getTabsBar()->setTabs(ui, active);
    Serialization::SceneSerializer::deserializeFromByteArray(
        m_tabStates[active].data, m_canvasWidget->getScene(), m_canvasWidget->getCamera());
    m_canvasWidget->getCommandHistory().clear();
    restoreBatchResults();
    restoreActiveGenerationState();
    m_canvasWidget->update();
    updateStatusInfo();
    return true;
}

bool MainWindow::loadReactProject(const QByteArray &data) {
    const auto root = QJsonDocument::fromJson(data).object();
    if (!root.contains("tabs") || !root["tabs"].isArray())
        return false;
    const auto tabs = root["tabs"].toArray();
    if (tabs.isEmpty() || tabs.size() > 500)
        return false;

    std::unordered_map<QString, TabState> states;
    std::vector<UI::ProjectTab> ui;
    for (const auto &value : tabs) {
        const auto tab = value.toObject();
        const auto id = tab["id"].toString();
        const auto name = tab["name"].toString();
        if (id.isEmpty() || states.contains(id))
            return false;

        QJsonObject stateObj = tab["state"].toObject();
        Canvas::CanvasScene tabScene;
        Canvas::CanvasCamera tabCamera;
        if (!Serialization::SceneSerializer::importReactCanvas(stateObj, tabScene, tabCamera,
                                                               m_canvasWidget->size()))
            return false;

        const auto bytes = Serialization::SceneSerializer::serializeToByteArray(tabScene, tabCamera);
        states[id] = TabState{id, name, {}, bytes, false};
        ui.push_back({id, name, false});
    }

    QString active = root["activeTabId"].toString();
    if (!states.contains(active))
        active = ui.front().id;

    Services::GraphExecutionEngine::instance().cancelExecution();
    m_tabStates = std::move(states);
    m_activeTabId = active;
    m_canvasWidget->setDocumentId(active);
    m_appHeader->getTabsBar()->setTabs(ui, active);
    Serialization::SceneSerializer::deserializeFromByteArray(
        m_tabStates[active].data, m_canvasWidget->getScene(), m_canvasWidget->getCamera());
    m_canvasWidget->getCommandHistory().clear();
    restoreBatchResults();
    restoreActiveGenerationState();
    m_canvasWidget->update();
    updateStatusInfo();
    return true;
}

void MainWindow::onOpenProject() {
    const auto path = QFileDialog::getOpenFileName(
        this, "Open Project / Canvas", Services::StoragePaths::directory(Services::StoragePaths::Category::Projects),
        "Supported files (*.pmpx *.pmcx *.pmp *.pmc *.pmproj *.json);;Native project (*.pmpx);;Native canvas "
        "(*.pmcx);;React project (*.pmp);;React canvas (*.pmc);;All files (*.*)");
    if (path.isEmpty())
        return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "Open failed", file.errorString());
        return;
    }
    const auto data = file.readAll();
    const auto root = QJsonDocument::fromJson(data).object();
    bool ok = false;
    if (root["format"].toString() == "PromptModifier2.Project") {
        ok = loadWorkspace(data);
        if (ok)
            m_projectPath = path;
    } else if (root["type"].toString() == "prompt-modifier-project" ||
               (root.contains("tabs") && root["tabs"].isArray() && !root.contains("format"))) {
        ok = loadReactProject(data);
        if (ok)
            m_projectPath = path;
    } else {
        const bool reactCanvas = root["type"].toString() == "prompt-modifier-canvas" ||
                                 (!root.contains("format") && root["nodes"].isArray());
        ok = reactCanvas
                 ? Serialization::SceneSerializer::importReactCanvas(
                       root, m_canvasWidget->getScene(), m_canvasWidget->getCamera(), m_canvasWidget->size())
                 : Serialization::SceneSerializer::deserializeFromByteArray(data, m_canvasWidget->getScene(),
                                                                            m_canvasWidget->getCamera());
        if (ok) {
            Services::GraphExecutionEngine::instance().cancelExecution();
            m_canvasWidget->getCommandHistory().clear();
            auto &state = m_tabStates[m_activeTabId];
            state.filePath = path;
            state.name = QFileInfo(path).completeBaseName();
            m_appHeader->getTabsBar()->renameTab(m_activeTabId, state.name);
            m_canvasWidget->update();
            updateStatusInfo();
        }
    }
    if (!ok)
        QMessageBox::warning(this, "Open failed", "Unsupported or damaged document.");
    else {
        onAutosaveTick();
        m_appHeader->showToast("Document loaded", "success");
    }
}

void MainWindow::onSaveProject() {
    if (m_canvasWidget)
        m_canvasWidget->finishInNodeTextEdit();
    const auto projectDirectory = Services::StoragePaths::directory(Services::StoragePaths::Category::Projects);
    const auto canvasDirectory = Services::StoragePaths::directory(Services::StoragePaths::Category::Canvas);
    if (projectDirectory.isEmpty() || canvasDirectory.isEmpty()) {
        QMessageBox::warning(this, "Save failed", "Cannot create project/canvas storage folders.");
        return;
    }
    QFileDialog dialog(this, "Save Project / Canvas",
        m_projectPath.isEmpty() ? QDir(projectDirectory).filePath("project.pmpx") : m_projectPath,
        "Native project (*.pmpx);;Native canvas (*.pmcx)");
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix("pmpx");
    connect(&dialog, &QFileDialog::filterSelected, &dialog, [&dialog, projectDirectory, canvasDirectory](const QString& filter) {
        const bool canvas = filter.contains("pmcx");
        dialog.setDefaultSuffix(canvas ? "pmcx" : "pmpx");
        const auto currentDirectory = dialog.directory().absolutePath();
        if (currentDirectory == projectDirectory || currentDirectory == canvasDirectory)
            dialog.setDirectory(canvas ? canvasDirectory : projectDirectory);
    });
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty()) return;
    const QString selected = dialog.selectedNameFilter();
    auto path = dialog.selectedFiles().first();
    const bool canvas =
        selected.contains("pmcx") || QFileInfo(path).suffix().compare("pmcx", Qt::CaseInsensitive) == 0;
    if (canvas && QFileInfo(path).suffix().compare("pmpx", Qt::CaseInsensitive) == 0)
        path = QFileInfo(path).path()+"/"+QFileInfo(path).completeBaseName()+".pmcx";
    if (QFileInfo(path).suffix().isEmpty())
        path += canvas ? ".pmcx" : ".pmpx";
    const auto bytes = canvas ? Serialization::SceneSerializer::serializeToByteArray(
                                    m_canvasWidget->getScene(), m_canvasWidget->getCamera())
                              : serializeWorkspace();
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        QMessageBox::warning(this, "Save failed", file.errorString());
        return;
    }
    if (canvas)
        m_tabStates[m_activeTabId].filePath = path;
    else
        m_projectPath = path;
    onAutosaveTick();
    Services::Notifications::fileSaved(path, canvas ? "Холст сохранён" : "Проект сохранён");
}

} // namespace App
