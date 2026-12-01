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
    applyImageResults(document, id, token, {{frame, path}});
}

void MainWindow::applyImageResults(const QString& document, quint64 id, const QString& token,
                                   const QList<QPair<int, QString>>& frames) {
    if (frames.isEmpty() || !m_tabStates.contains(document)) return;
    const auto valid = [](int frame, const QString& path) { return frame >= 0 && frame <= 1024 && !path.isEmpty(); };
    if (document == m_activeTabId) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_canvasWidget->getScene().getEntity(id));
        if (!node || node->getProperty("generation_token", "") != token.toStdString()) return;
        auto outputs = node->getEditorOutputImages();
        std::string last;
        for (const auto& [frame, path] : frames) {
            if (!valid(frame, path)) continue;
            if (frame >= int(outputs.size())) outputs.resize(frame + 1);
            last = outputs[frame] = path.toStdString();
        }
        if (last.empty()) return;
        if (outputs != node->getEditorOutputImages()) node->setEditorOutputImages(outputs);
        node->setOutputImagePath(last);
        if (node->getKind() == Canvas::NodeKind::ImageOutput) node->setImagePathA(last);
        m_canvasWidget->update();
        requestRealtimeSave();
        return;
    }
    auto &state = m_tabStates[document];
    auto root = QJsonDocument::fromJson(state.data).object();
    auto entities = root["entities"].toArray();
    for (int i = 0; i < entities.size(); ++i) {
        auto entity = entities[i].toObject();
        if (quint64(entity["id"].toInteger()) != id) continue;
        auto props = entity["properties"].toObject();
        if (props["generation_token"].toString() != token) return;
        auto outputs = entity["editorOutputImages"].toArray();
        const bool editor = entity["kind"].toInt() == int(Canvas::NodeKind::ImageEditor);
        auto history = props["editor_history"].toString().split('\n', Qt::SkipEmptyParts);
        const auto removed = props["editor_history_removed"].toString().split('\n', Qt::SkipEmptyParts);
        QString last;
        for (const auto& [frame, path] : frames) {
            if (!valid(frame, path)) continue;
            while (outputs.size() <= frame) outputs.append("");
            outputs[frame] = last = path;
            if (editor && !history.contains(path) && !removed.contains(path)) history.append(path);
        }
        if (last.isEmpty()) return;
        if (editor && !history.isEmpty()) {
            props["editor_history"] = history.join('\n') + '\n';
            entity["properties"] = props;
        }
        entity["editorOutputImages"] = outputs;
        entity["outputImagePath"] = last;
        if (entity["kind"].toInt() == int(Canvas::NodeKind::ImageOutput)) entity["imagePathA"] = last;
        if (entity == entities[i].toObject()) return;
        entities[i] = entity;
        root["entities"] = entities;
        state.data = QJsonDocument(root).toJson(QJsonDocument::Compact);
        state.isModified = true;
        requestRealtimeSave();
        return;
    }
}

void MainWindow::restoreBatchResults() {
    for (const auto& job : Services::BatchImageService::instance().jobs()) {
        QList<QPair<int, QString>> frames;
        for (const auto& item : job.items)
            if (!item.output.isEmpty()) frames.append({item.frame, item.output});
        applyImageResults(job.document, job.nodeId, job.originToken, frames);
    }
}

void MainWindow::restoreActiveGenerationState() {
    QHash<QString, QList<const Services::GenerationTask*>> tasksByOwner;
    for (const auto& task : Services::GenerationQueue::instance().tasks())
        if (!task.owner.isEmpty()) tasksByOwner[task.owner].append(&task);
    QHash<quint64, QList<const Services::BatchImageJob*>> batchesByNode;
    for (const auto& job : Services::BatchImageService::instance().jobs())
        if (job.document == m_activeTabId) batchesByNode[job.nodeId].append(&job);
    for (const auto &[id, entity] : m_canvasWidget->getScene().getAllEntities()) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        if (!node)
            continue;
        const auto owner = m_activeTabId + ":" + QString::number(id);
        QStringList tasks;
        for (const auto* entry : tasksByOwner.value(owner)) {
            const auto& task = *entry;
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
        for (const auto* entry : batchesByNode.value(id)) {
            const auto& job = *entry;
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
        if (!tasks.isEmpty() || !node->getProperty("active_task_ids").empty())
            node->setProperty("active_task_ids", tasks.join(';').toStdString());
        if (!batch.isEmpty() || !node->getProperty("active_batch_id").empty())
            node->setProperty("active_batch_id", batch.toStdString());
        node->setGenerating(!tasks.isEmpty() || !batch.isEmpty());
    }
}

} // namespace App
