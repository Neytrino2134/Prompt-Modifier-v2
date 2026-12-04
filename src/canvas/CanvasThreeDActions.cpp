#include "modelviewer/GlbPreviewSession.h"
#include "CanvasWidgetSupport.h"
#include "services/TripoModels.h"
#include "services/ThreeDNodeRequest.h"
#include "services/TokenHub3DModels.h"
#include <QDateTime>
#include "ThreeDGeneratorLayout.h"
#include "app/ApiKeysWindow.h"
#include "app/UnifiedMenuStyle.h"
#include <QInputDialog>

namespace UI {

void CanvasWidget::openThreeDViewerForNode(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node)
        return;
    // The saved copy first: Tripo links expire after 7 days.
    QString modelUrl = QString::fromStdString(node->getProperty("threed_model_path", ""));
    if (modelUrl.isEmpty() || !QFile::exists(modelUrl))
        modelUrl = QString::fromStdString(node->getProperty("threed_model_url", ""));
    if (modelUrl.isEmpty()) {
        modelUrl = QString::fromStdString(node->getProperty("output_mesh_path", ""));
    }
    QString previewPath = QString::fromStdString(node->getOutputImagePath());
    if (previewPath.isEmpty()) {
        previewPath = QString::fromStdString(node->getImagePathA());
    }
    auto *dlg = new UI::ThreeDViewerModal(modelUrl, previewPath, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

namespace {
using ThreeDLayout = Canvas::ThreeDGeneratorLayout;
Services::ThreeDProvider &providerFor(const Canvas::NodeEntity &node) {
    return Services::ThreeDProviders::get(QString::fromStdString(node.getProperty("threed_provider", Services::ThreeDProviders::kDefault)));
}
bool tripoKeyMissing(const Canvas::NodeEntity &node) {
    return !providerFor(node).hasCredentials();
}
QString assetPrefix(const Canvas::NodeEntity &node) {
    auto name = QString::fromStdString(node.getProperty("threed_prompt", "")).simplified().left(40);
    return name.isEmpty() ? QString("3D_Model") : name;
}
} // namespace

void CanvasWidget::refreshThreeDNode(const std::shared_ptr<Canvas::NodeEntity> &node) {
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}

void CanvasWidget::setThreeDSlotImage(const std::shared_ptr<Canvas::NodeEntity> &node, int slot, const QString &path) {
    slot = std::clamp(slot, 0, 3);
    node->setProperty(std::string("threed_") + ThreeDLayout::kViews[size_t(slot)] + "_path", path.toStdString());
    if (slot == 0) {
        node->setImagePathA(path.toStdString());
        if (!path.isEmpty()) m_imageLoader.queueLoad(node->getId(), path.toStdString(), true);
    }
    refreshThreeDNode(node);
}

// The first empty view of the current mode, or the front view when all are filled.
static int firstFreeThreeDSlot(const ThreeDLayout &layout) {
    for (int i = 0; i < layout.slotCount(); ++i)
        if (layout.images[size_t(i)].empty()) return i;
    return 0;
}

void CanvasWidget::handleThreeDGeneratorMousePress(const std::shared_ptr<Canvas::NodeEntity> &node,
                                                   float localX, float localY, QMouseEvent *event) {
    if (!node || node->isCollapsed())
        return;
    using L = ThreeDLayout;
    const L layout(*node, tripoKeyMissing(*node));
    const QPointF local(localX, localY);
    const int control = layout.hit(local);
    const auto set = [&](const char *key, const std::string &value) {
        node->setProperty(key, value);
        refreshThreeDNode(node);
    };
    const auto toggle = [&](const char *key, const char *fallback) {
        return node->getProperty(key, fallback) == "true" ? std::string("false") : std::string("true");
    };
    const auto chooseImage = [&](int slot) {
        const QString file = QFileDialog::getOpenFileName(this, L::text("Select image for 3D generation", "Выберите изображение для 3D"),
                                                          Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
                                                          "Images (*.png *.jpg *.jpeg *.webp)");
        if (!file.isEmpty() && m_scene.getEntity(node->getId()) == node)
            setThreeDSlotImage(node, slot, file);
    };
    const auto popup = [&](QMenu &menu) {
        applyGlassSurface(&menu, UI::UnifiedMenuStyle::radius);
        UI::PopupMotion::prepareMenu(&menu);
        return menu.exec(event ? event->globalPosition().toPoint() : QCursor::pos());
    };
    auto &provider = providerFor(*node);
    const bool hy3d = layout.hy3d;
    const auto setModel = [&](const QString &id) {
        if (hy3d) {
            node->setProperty("threed_hy_model", id.toStdString());
            node->setProperty("threed_hy_faces", "0");
            refreshThreeDNode(node);
            return;
        }
        node->setProperty("threed_model_version", id.toStdString());
        node->setProperty("threed_face_limit", "0");
        const auto *option = Services::Tripo::findModel(id);
        if (!option || option->maxQuadFaces == 0) node->setProperty("threed_quad_mesh", "false");
        refreshThreeDNode(node);
    };
    const QString currentModel = Services::ThreeDNode::model(*node);

    if (control < 0) {
        if (Canvas::NodeLayout::hitTestTextField(*node, local))
            startInNodeTextEdit(node, "threed_prompt", local);
        return;
    }
    if (layout.busy && control != L::Generate && control != L::CopyTask && control != L::ViewInputs &&
        control != L::ViewRender && control != L::OptAutoSave && control != L::Balance && control != L::KeyBanner)
        return;

    switch (control) {
    case L::ProviderTripo: case L::ProviderHy3d: {
        const bool toHy3d = control == L::ProviderHy3d;
        if (toHy3d == hy3d) return;
        // Multiview has no Hy3D counterpart yet and Tripo has no text input: both fall back to one image.
        const auto mode = node->getProperty("threed_mode", "multiview_to_3d");
        if ((toHy3d && mode == "multiview_to_3d") || (!toHy3d && mode == "text_to_3d"))
            node->setProperty("threed_mode", "image_to_3d");
        node->setProperty("threed_error", "");
        set("threed_provider", toHy3d ? "hy3d" : "tripo");
        return;
    }
    case L::TabMultiview: set("threed_mode", hy3d ? "text_to_3d" : "multiview_to_3d"); return;
    case L::TabImage: set("threed_mode", "image_to_3d"); return;
    case L::KeyBanner: {
        ApiKeysWindow window(this);
        window.exec();
        refreshThreeDNode(node);
        return;
    }
    case L::ViewInputs: set("threed_tab", "preview3d"); return;
    case L::ViewRender: set("threed_tab", "rendered"); return;
    case L::Upload: chooseImage(firstFreeThreeDSlot(layout)); return;
    case L::Paste: {
        const auto items = m_clipboardService.extractClipboardItems();
        QString path;
        if (!items.empty() && items[0].type == Services::ClipboardItem::Type::FilePath)
            path = QString::fromStdString(items[0].filePath);
        else if (!items.empty() && !items[0].image.isNull())
            path = Services::StoragePaths::saveImage(items[0].image, Services::StoragePaths::Category::Images,
                                                     Services::StoragePaths::stampedName("3D_View", "png"));
        if (path.isEmpty()) {
            emit statusMessageChanged("No image found on clipboard");
            return;
        }
        setThreeDSlotImage(node, firstFreeThreeDSlot(layout), path);
        return;
    }
    case L::ClearAll:
        for (int i = 3; i >= 0; --i)
            setThreeDSlotImage(node, i, {});
        return;
    case L::Slot0: case L::Slot1: case L::Slot2: case L::Slot3: {
        chooseImage(control - L::Slot0);
        return;
    }
    case L::SlotClear0: case L::SlotClear1: case L::SlotClear2: case L::SlotClear3:
        setThreeDSlotImage(node, control - L::SlotClear0, {});
        return;
    case L::ModelPrev: case L::ModelNext: {
        const auto list = provider.models();
        int index = 0;
        while (index < int(list.size()) && currentModel != list[size_t(index)].id) ++index;
        index = std::clamp(index + (control == L::ModelNext ? 1 : -1), 0, int(list.size()) - 1);
        setModel(list[size_t(index)].id);
        return;
    }
    case L::ModelName: {
        QMenu menu(this);
        for (const auto &option : provider.models()) {
            auto *action = menu.addAction(QString("%1  ·  %2   (%3)").arg(option.label, option.badge, option.id));
            action->setData(option.id);
            action->setCheckable(true);
            action->setChecked(currentModel == option.id);
        }
        if (auto *chosen = popup(menu); chosen && m_scene.getEntity(node->getId()) == node)
            setModel(chosen->data().toString());
        return;
    }
    case L::FaceLimit: {
        if (hy3d) {
            const auto caps = provider.capabilities(currentModel);
            const int current = std::atoi(node->getProperty("threed_hy_faces", "0").c_str());
            QMenu menu(this);
            for (const int faces : {0, 5000, 10000, 20000, 50000, 100000, 200000, 500000, 1000000, 1500000, 2000000}) {
                if (faces > 0 && (faces < caps.minFaces || faces > caps.maxFaces)) continue;
                const QString text = faces == 0 ? L::text("Auto (Hy3D default, up to 2M)", "Авто (по умолчанию Hy3D, до 2M)")
                                     : faces >= 1000000 ? QString::number(faces / 1000000.0, 'g', 2) + "M"
                                                        : QString::number(faces / 1000) + "K";
                auto *action = menu.addAction(text);
                action->setData(faces);
                action->setCheckable(true);
                action->setChecked(faces == current);
            }
            menu.addSeparator();
            auto *strict = menu.addAction(L::text("Exact face count (strict mode)", "Точное число полигонов (strict)"));
            strict->setData(-1);
            strict->setCheckable(true);
            strict->setChecked(node->getProperty("threed_hy_face_strict", "false") == "true");
            if (auto *chosen = popup(menu); chosen && m_scene.getEntity(node->getId()) == node) {
                if (chosen->data().toInt() < 0) set("threed_hy_face_strict", toggle("threed_hy_face_strict", "false"));
                else set("threed_hy_faces", std::to_string(chosen->data().toInt()));
            }
            return;
        }
        const auto *option = Services::Tripo::findModel(Services::Tripo::normalizeModel(QString::fromStdString(node->getProperty("threed_model_version", Services::Tripo::kDefaultModel))));
        const bool quad = node->getProperty("threed_quad_mesh", "false") == "true";
        const int max = option ? (quad && option->maxQuadFaces ? option->maxQuadFaces : option->maxFaces) : 500000;
        const int current = std::atoi(node->getProperty("threed_face_limit", "0").c_str());
        QMenu menu(this);
        for (const int faces : {0, 10000, 20000, 25000, 50000, 100000, 150000, 500000, 1000000, 1500000, 2000000}) {
            if (faces > max) continue;
            const QString text = faces == 0 ? L::text("Auto (Tripo decides)", "Авто (решает Tripo)")
                                 : faces >= 1000000 ? QString::number(faces / 1000000.0, 'g', 2) + "M"
                                                    : QString::number(faces / 1000) + "K";
            auto *action = menu.addAction(text);
            action->setData(faces);
            action->setCheckable(true);
            action->setChecked(faces == current);
        }
        if (auto *chosen = popup(menu); chosen && m_scene.getEntity(node->getId()) == node)
            set("threed_face_limit", std::to_string(chosen->data().toInt()));
        return;
    }
    case L::Quality0: case L::Quality1: case L::Quality2: {
        if (hy3d) {
            if (node->getProperty("threed_hy_texture", "true") != "true") return;
            set("threed_hy_tex_res", Services::TokenHub3D::kTextureResolutions[control - L::Quality0]);
            return;
        }
        if (node->getProperty("threed_texture", "true") != "true") return;
        static const char *values[] = {"standard", "detailed", "extreme"};
        set("threed_texture_quality", values[control - L::Quality0]);
        return;
    }
    case L::OptTexture:
        if (hy3d) set("threed_hy_texture", toggle("threed_hy_texture", "true"));
        else set("threed_texture", toggle("threed_texture", "true"));
        return;
    case L::OptPbr:
        if (hy3d) {
            if (node->getProperty("threed_hy_texture", "true") == "true") set("threed_hy_pbr", toggle("threed_hy_pbr", "false"));
            return;
        }
        if (node->getProperty("threed_texture", "true") == "true") set("threed_pbr", toggle("threed_pbr", "true"));
        return;
    case L::OptBake:
        if (node->getProperty("threed_hy_texture", "true") == "true") set("threed_hy_bake", toggle("threed_hy_bake", "false"));
        return;
    case L::OptStyle: {
        if (!layout.textMode) return;
        QMenu menu(this);
        const auto current = node->getProperty("threed_hy_style", "");
        for (const auto &option : Services::TokenHub3D::styles()) {
            auto *action = menu.addAction(QString::fromLatin1(option.label));
            action->setData(QString::fromLatin1(option.id));
            action->setCheckable(true);
            action->setChecked(current == option.id);
        }
        if (auto *chosen = popup(menu); chosen && m_scene.getEntity(node->getId()) == node)
            set("threed_hy_style", chosen->data().toString().toStdString());
        return;
    }
    case L::OptQuad: {
        if (hy3d) {
            if (node->getProperty("threed_hy_texture", "true") == "true") set("threed_hy_seamless", toggle("threed_hy_seamless", "false"));
            return;
        }
        const auto *option = Services::Tripo::findModel(Services::Tripo::normalizeModel(QString::fromStdString(node->getProperty("threed_model_version", Services::Tripo::kDefaultModel))));
        if (!option || option->maxQuadFaces == 0) return;
        node->setProperty("threed_face_limit", "0");
        set("threed_quad_mesh", toggle("threed_quad_mesh", "false"));
        return;
    }
    case L::OptAutoSave:
        if (!hy3d) set("threed_auto_save", toggle("threed_auto_save", "true"));
        return;
    case L::Balance:
        Services::TripoClient::instance().fetchBalance([this, weak = std::weak_ptr<Canvas::NodeEntity>(node)](bool ok, double balance, const QString &error) {
            const auto n = weak.lock();
            if (!n || m_scene.getEntity(n->getId()) != n) return;
            if (ok) n->setProperty("threed_balance", QString::number(balance, 'f', 0).toStdString());
            emit statusMessageChanged(ok ? QString("Tripo balance: %1 credits").arg(balance, 0, 'f', 0) : error);
            refreshThreeDNode(n);
        });
        return;
    case L::DismissError: set("threed_error", ""); return;
    case L::CopyTask:
        QGuiApplication::clipboard()->setText(QString::fromStdString(node->getProperty("threed_task_id", "")));
        emit statusMessageChanged(provider.displayName() + " task ID copied");
        return;
    case L::LoadTask: {
        bool ok = false;
        const QString id = QInputDialog::getText(this, L::text("Load %1 task", "Загрузить задачу %1").arg(provider.displayName()),
                                                 L::text("Task ID (reads the task status; does not spend credits):",
                                                         "ID задачи (читает статус задачи, кредиты не тратит):"),
                                                 QLineEdit::Normal, QString::fromStdString(node->getProperty("threed_task_id", "")), &ok).trimmed();
        if (ok && !id.isEmpty() && m_scene.getEntity(node->getId()) == node)
            startThreeDMonitoring(node, id);
        return;
    }
    case L::Generate:
        if (layout.busy) {
            const std::string taskId = node->getProperty("threed_local_job", node->getProperty("threed_task_id", ""));
            if (!taskId.empty()) Services::ThreeDProviders::cancel(QString::fromStdString(taskId));
            node->setProperty("threed_status", "cancelled");
            refreshThreeDNode(node);
            emit statusMessageChanged(hy3d ? "Stopped watching the Hy3D task. TokenHub has no cancel: the task keeps running and its credits are charged."
                                           : "Stopped watching the Tripo task; it may still finish on Tripo.");
        } else {
            triggerThreeDGenerate(node);
        }
        return;
    case L::SaveGlb: {
        const auto source = QString::fromStdString(node->getProperty("threed_model_path", ""));
        const auto url = QString::fromStdString(node->getProperty("threed_model_url", ""));
        if (source.isEmpty() && url.isEmpty()) return;
        const auto suggested = Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Models,
                                                                  Services::StoragePaths::stampedName(assetPrefix(*node), "glb"));
        const auto target = QFileDialog::getSaveFileName(this, L::text("Save 3D model", "Сохранить 3D-модель"), suggested, "GLB model (*.glb)");
        if (target.isEmpty()) return;
        if (!source.isEmpty() && QFile::exists(source)) {
            QFile::remove(target);
            emit statusMessageChanged(QFile::copy(source, target) ? "3D model saved: " + target : "Cannot save the 3D model to " + target);
            return;
        }
        Services::TripoClient::instance().downloadFile(url, target, [this](bool ok, const QString &path, const QString &error) {
            emit statusMessageChanged(ok ? "3D model saved: " + path : "Download failed: " + error);
        });
        return;
    }
    case L::OpenViewer:
        if (layout.hasModel) openThreeDViewerForNode(node);
        return;
    default: return;
    }
}

void CanvasWidget::applyThreeDResult(Canvas::EntityId nodeId, bool success, const QString &status, const QString &taskId,
                                     const QString &modelUrl, const QString &renderUrl, const QString &error) {
    auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(nodeId));
    if (!n) return;
    n->setProperty("threed_local_job", "");
    if (!taskId.isEmpty()) n->setProperty("threed_task_id", taskId.toStdString());
    if (!success) {
        n->setProperty("threed_status", status.isEmpty() ? "failed" : status.toStdString());
        n->setProperty("threed_error", error.toStdString());
        refreshThreeDNode(n);
        emit statusMessageChanged("3D generation failed: " + error);
        return;
    }
    n->setProperty("threed_status", "success");
    n->setProperty("threed_progress", "100");
    n->setProperty("threed_error", "");
    n->setProperty("threed_model_url", modelUrl.toStdString());
    n->setProperty("threed_model_path", "");
    refreshThreeDNode(n);
    emit statusMessageChanged("3D generation completed");

    // Tripo deletes outputs after 7 days, so keep local copies: the render always, the GLB when auto-save is on.
    const auto prefix = assetPrefix(*n);
    const auto weak = std::weak_ptr<Canvas::NodeEntity>(n);
    if (!renderUrl.isEmpty()) {
        const auto path = Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Images,
                                                             Services::StoragePaths::stampedName(prefix + "_render", QFileInfo(QUrl(renderUrl).path()).suffix().isEmpty() ? QString("png") : QFileInfo(QUrl(renderUrl).path()).suffix()));
        Services::TripoClient::instance().downloadFile(renderUrl, path, [this, weak](bool ok, const QString &file, const QString &) {
            const auto node = weak.lock();
            if (!ok || !node || m_scene.getEntity(node->getId()) != node) return;
            node->setOutputImagePath(file.toStdString());
            refreshThreeDNode(node);
        });
    }
    // TokenHub does not say how long its links live: Hy3D results are always saved.
    if (n->getProperty("threed_auto_save", "true") == "true" || Services::ThreeDNode::isHy3d(*n)) {
        const auto path = Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Models,
                                                             Services::StoragePaths::stampedName(prefix, "glb"));
        Services::TripoClient::instance().downloadFile(modelUrl, path, [this, weak, modelUrl](bool ok, const QString &file, const QString &error) {
            const auto node = weak.lock();
            if (!node || m_scene.getEntity(node->getId()) != node) return;
            if (!ok) {
                emit statusMessageChanged("Cannot save the GLB: " + error);
                return;
            }
            node->setProperty("threed_model_path", file.toStdString());
            // Connected 3D viewers show the local copy, which outlives the Tripo link.
            for (const auto &connection : m_scene.getConnectionsForNode(node->getId())) {
                if (connection->getFromNodeId() != node->getId() || connection->getFromPortId() != "out_mesh") continue;
                auto viewer = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(connection->getToNodeId()));
                if (viewer && viewer->getKind() == Canvas::NodeKind::ThreeDViewer &&
                    QString::fromStdString(viewer->getProperty("threed_model_url", "")) == modelUrl) {
                    viewer->setProperty("threed_model_url", file.toStdString());
                    viewer->setProperty("threed_file_name", QFileInfo(file).fileName().toStdString());
                    refreshThreeDNode(viewer);
                }
            }
            emit statusMessageChanged("3D model saved: " + file);
        });
    }
    // Hand the model to connected 3D viewers right away.
    for (const auto &connection : m_scene.getConnectionsForNode(nodeId)) {
        if (connection->getFromNodeId() != nodeId || connection->getFromPortId() != "out_mesh") continue;
        auto viewer = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(connection->getToNodeId()));
        if (!viewer || viewer->getKind() != Canvas::NodeKind::ThreeDViewer) continue;
        viewer->setProperty("threed_model_url", modelUrl.toStdString());
        refreshThreeDNode(viewer);
    }
}

void CanvasWidget::startThreeDMonitoring(const std::shared_ptr<Canvas::NodeEntity> &node, const QString &remoteTaskId) {
    const Canvas::EntityId nodeId = node->getId();
    node->setProperty("threed_status", "queued");
    node->setProperty("threed_progress", "0");
    node->setProperty("threed_error", "");
    node->setProperty("threed_task_id", remoteTaskId.toStdString());
    node->setProperty("threed_started_at", std::to_string(QDateTime::currentMSecsSinceEpoch()));
    auto &provider = providerFor(*node);
    const auto job = provider.resumeGeneration(
        remoteTaskId, Services::ThreeDNode::model(*node),
        [this, nodeId](int progress, const QString &status) {
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(nodeId));
            if (!n) return;
            n->setProperty("threed_status", status.toLower().toStdString());
            n->setProperty("threed_progress", std::to_string(progress));
            refreshThreeDNode(n);
        },
        [this, nodeId](bool success, const Services::ThreeDResult &result) {
            applyThreeDResult(nodeId, success, result.status, result.taskId, result.modelUrl, result.renderUrl, result.errorMessage);
        });
    node->setProperty("threed_local_job", job.toStdString());
    refreshThreeDNode(node);
}

void CanvasWidget::triggerThreeDGenerate(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;
    auto &provider = providerFor(*node);
    if (!provider.hasCredentials()) {
        node->setProperty("threed_error", provider.credentialsError().toStdString());
        refreshThreeDNode(node);
        return;
    }

    Services::ThreeDRequest req = Services::ThreeDNode::settings(*node);
    const QString prompt = QString::fromStdString(node->getProperty("threed_prompt", ""));
    if (req.mode == "text_to_3d") {
        req.prompt = prompt;
        if (req.prompt.trimmed().isEmpty()) {
            node->setProperty("threed_error", "Write a prompt for Text to 3D first.");
            refreshThreeDNode(node);
            return;
        }
    } else {
        req.frontImagePath = QString::fromStdString(ThreeDLayout::slotPath(*node, 0));
        if (req.mode == "multiview_to_3d") {
            req.leftImagePath = QString::fromStdString(node->getProperty("threed_left_path", ""));
            req.backImagePath = QString::fromStdString(node->getProperty("threed_back_path", ""));
            req.rightImagePath = QString::fromStdString(node->getProperty("threed_right_path", ""));
        }
        // Tripo ignores the prompt; Hy3D would refuse image + prompt, and here the text only names the asset.
        if (provider.id() != QLatin1String("hy3d")) req.prompt = prompt;
        if (req.frontImagePath.isEmpty()) {
            node->setProperty("threed_error", req.mode == "multiview_to_3d" ? "The front view is required." : "Add a source image first.");
            refreshThreeDNode(node);
            return;
        }
    }

    node->setProperty("threed_status", "uploading");
    node->setProperty("threed_progress", "5");
    node->setProperty("threed_error", "");
    node->setProperty("threed_task_id", "");
    node->setProperty("threed_started_at", std::to_string(QDateTime::currentMSecsSinceEpoch()));
    refreshThreeDNode(node);
    emit statusMessageChanged(provider.id() == QLatin1String("hy3d") ? "Sending the request to Tencent Hy3D (TokenHub)..."
                                                                      : "Uploading images to Tripo AI for 3D generation...");

    const Canvas::EntityId nodeId = node->getId();
    // Shows the remote task id as soon as the task is accepted, before the first status poll.
    auto submitted = std::make_shared<QMetaObject::Connection>();
    auto job = std::make_shared<QString>();
    *submitted = connect(&provider, &Services::ThreeDProvider::taskSubmitted, this,
                         [this, nodeId, job](const QString &local, const QString &remote) {
                             if (local != *job) return;
                             if (auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(nodeId))) {
                                 n->setProperty("threed_task_id", remote.toStdString());
                                 refreshThreeDNode(n);
                             }
                         });
    *job = provider.startGeneration(
        req,
        [this, nodeId](int progress, const QString &statusMsg) {
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(nodeId));
            if (!n)
                return;
            n->setProperty("threed_status", statusMsg.startsWith("Uploading") ? "uploading" : statusMsg.toLower().toStdString());
            n->setProperty("threed_progress", std::to_string(progress));
            refreshThreeDNode(n);
        },
        [this, nodeId, submitted](bool success, const Services::ThreeDResult &result) {
            QObject::disconnect(*submitted);
            applyThreeDResult(nodeId, success, result.status, result.taskId, result.modelUrl, result.renderUrl, result.errorMessage);
        });
    node->setProperty("threed_local_job", job->toStdString());
}

void CanvasWidget::handleThreeDViewerMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                                float localY, QMouseEvent *event) {
    if (!node || node->isCollapsed())
        return;

    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float contentY = node->getHeaderHeight() + 6.0f;
    float contentW = nw - 20.0f;

    // 1. Top Toolbar Buttons
    float barH = 26.0f;
    float curX = 10.0f;

    QRectF openBtn(curX, contentY, 80, barH);
    curX += 84.0f;
    QRectF samplesBtn(curX, contentY, 74, barH);
    curX += 78.0f;
    QRectF autoBtn(curX, contentY, 32, barH);
    curX += 36.0f;
    QRectF resetBtn(curX, contentY, 32, barH);
    curX += 36.0f;
    QRectF snapBtn(curX, contentY, 32, barH);

    if (openBtn.contains(localX, localY)) {
        QString file =
            QFileDialog::getOpenFileName(this, "Open 3D Model File", Services::StoragePaths::directory(Services::StoragePaths::Category::Models), "GLB models (*.glb)");
        if (!file.isEmpty()) {
            node->setProperty("threed_model_url", file.toStdString());
            node->setProperty("threed_file_name", QFileInfo(file).fileName().toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged(QString("Loaded 3D Model: %1").arg(QFileInfo(file).fileName()));
        }
        return;
    }

    if (samplesBtn.contains(localX, localY)) {
        QMenu menu(this);
        menu.setStyleSheet("QMenu { background-color: #1e293b; color: #f8fafc; border: 1px solid #475569; } "
                           "QMenu::item:selected { background-color: #0284c7; }");
        menu.addAction("💎 Procedural Diamond (Built-in)", [this, node]() {
            node->setProperty("threed_model_url", "gem");
            node->setProperty("threed_file_name", "Diamond.glb");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        });
        menu.addAction("📦 Procedural Cube (Built-in)", [this, node]() {
            node->setProperty("threed_model_url", "cube");
            node->setProperty("threed_file_name", "Cube.glb");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        });
        menu.addSeparator();
        menu.addAction("🧑‍🚀 Astronaut (Khronos)", [this, node]() {
            node->setProperty("threed_model_url",
                              "https://modelviewer.dev/shared-assets/models/Astronaut.glb");
            node->setProperty("threed_file_name", "Astronaut.glb");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        });
        menu.addAction("🤖 Robot Expressive", [this, node]() {
            node->setProperty("threed_model_url",
                              "https://modelviewer.dev/shared-assets/models/RobotExpressive.glb");
            node->setProperty("threed_file_name", "RobotExpressive.glb");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        });
        menu.addAction("🛸 Drone Quadcopter", [this, node]() {
            node->setProperty("threed_model_url",
                              "https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Models/master/2.0/"
                              "Drone/glTF-Binary/Drone.glb");
            node->setProperty("threed_file_name", "Drone.glb");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        });
        menu.exec(mapToGlobal(event->pos()));
        return;
    }

    if (autoBtn.contains(localX, localY)) {
        bool cur = (node->getProperty("threed_auto_rotate", "true") == "true");
        node->setProperty("threed_auto_rotate", cur ? "false" : "true");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    if (resetBtn.contains(localX, localY)) {
        node->setProperty("threed_yaw", "0");
        node->setProperty("threed_pitch", "20");
        node->setProperty("threed_distance", "2.5");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("3D camera view reset");
        return;
    }

    if (snapBtn.contains(localX, localY)) {
        triggerThreeDViewerSnapshot(node);
        return;
    }

    // 2. Viewport Box Area (start orbit drag)
    float vpY = contentY + barH + 6.0f;
    float bottomRowH = 32.0f;
    float vpH = nh - vpY - bottomRowH - 12.0f;
    QRectF vpRect(10, vpY, contentW, vpH);

    if (vpRect.contains(localX, localY)) {
        m_isOrbiting3D = true;
        node->setProperty("threed_auto_rotate", "false");
        m_orbitingNodeId = node->getId();
        m_orbitStartMousePos = event->pos();
        m_orbitInitialYaw = static_cast<float>(std::atof(node->getProperty("threed_yaw", "0").c_str()));
        m_orbitInitialPitch = static_cast<float>(std::atof(node->getProperty("threed_pitch", "20").c_str()));
        return;
    }

    // 3. Bottom Bar: Swatches, Wireframe, Inspector
    float btmY = vpRect.bottom() + 6.0f;
    float swatchX = 14.0f;
    const char *colors[] = {"#383a3e", "#1e293b", "#000000", "#374151", "#f8fafc"};
    for (const char *c : colors) {
        QRectF sw(swatchX, btmY + 4.0f, 18.0f, 18.0f);
        if (sw.contains(localX, localY)) {
            node->setProperty("threed_bg", c);
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
        swatchX += 24.0f;
    }

    QRectF wireR(swatchX + 6.0f, btmY + 2.0f, 76.0f, 22.0f);
    if (wireR.contains(localX, localY)) {
        bool cur = (node->getProperty("threed_wireframe", "false") == "true");
        node->setProperty("threed_wireframe", cur ? "false" : "true");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    float modalW = 86.0f;
    QRectF modalBtn(10 + contentW - modalW, btmY + 2.0f, modalW, 22.0f);
    if (modalBtn.contains(localX, localY)) {
        auto *modal =
            new UI::ThreeDViewerModal(QString::fromStdString(node->getProperty("threed_model_url", "")),
                                      QString::fromStdString(node->getOutputImagePath()), this);
        modal->show();
        return;
    }
}

void CanvasWidget::triggerThreeDViewerSnapshot(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;

    const auto model = QString::fromStdString(node->getProperty("threed_model_url", ""));
    if (model.isEmpty()) {
        emit statusMessageChanged("No 3D model loaded to take snapshot");
        return;
    }

    Services::GlbRenderOptions opt;
    opt.width = 800;
    opt.height = 600;
    opt.yaw = static_cast<float>(std::atof(node->getProperty("threed_yaw", "0").c_str()));
    opt.pitch = static_cast<float>(std::atof(node->getProperty("threed_pitch", "20").c_str()));
    opt.distance = static_cast<float>(std::atof(node->getProperty("threed_distance", "2.5").c_str()));
    opt.exposure = static_cast<float>(std::atof(node->getProperty("threed_exposure", "1.0").c_str()));
    opt.backgroundColor = QColor(QString::fromStdString(node->getProperty("threed_bg", "#383a3e")));
    opt.wireframe = (node->getProperty("threed_wireframe", "false") == "true");
    opt.meshColor = QColor(0, 210, 255);

    auto* capture = new ModelViewer::GlbPreviewSession(this);
    connect(capture, &ModelViewer::GlbPreviewSession::changed, this,
            [this, capture, origin = std::weak_ptr<Canvas::NodeEntity>(node), document = m_documentId, model] {
        capture->deleteLater();
        const auto node = origin.lock();
        if (!node || document != m_documentId || m_scene.getEntity(node->getId()) != node ||
            QString::fromStdString(node->getProperty("threed_model_url", "")) != model) return;
        if (capture->frame().isNull()) {
            emit statusMessageChanged(capture->error().isEmpty() ? "Cannot render snapshot" : capture->error());
            return;
        }
        const auto folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/snapshots";
        QDir().mkpath(folder);
        const auto path = folder + "/3d_snap_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
        if (!capture->frame().save(path,"PNG")) {
            emit statusMessageChanged("Cannot save 3D snapshot.");
            return;
        }
        QGuiApplication::clipboard()->setImage(capture->frame());
        node->setOutputImagePath(path.toStdString());
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged(QString("3D snapshot saved and copied: %1").arg(path));
    });
    capture->setSource(model);
    capture->request(opt);
}

} // namespace UI
