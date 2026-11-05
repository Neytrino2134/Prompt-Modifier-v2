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
        requestRealtimeSave();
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
        requestRealtimeSave();
        return;
    }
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

} // namespace App
