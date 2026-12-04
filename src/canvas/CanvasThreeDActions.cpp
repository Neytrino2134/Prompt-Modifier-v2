#include "modelviewer/GlbPreviewSession.h"
#include "CanvasWidgetSupport.h"
#include "services/TripoModels.h"

namespace UI {

void CanvasWidget::openThreeDViewerForNode(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node)
        return;
    QString modelUrl = QString::fromStdString(node->getProperty("threed_model_url", ""));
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

void CanvasWidget::handleThreeDGeneratorMousePress(const std::shared_ptr<Canvas::NodeEntity> &node,
                                                   float localX, float localY, QMouseEvent *event) {
    if (!node || node->isCollapsed())
        return;

    float nw = node->getBounds().width;
    float nh = node->getBounds().height;
    float contentY = node->getHeaderHeight() + 6.0f;
    float contentW = nw - 20.0f;

    // 1. Top Controls Bar: Mode Pills & Model Version Pill
    float topBarH = 26.0f;
    float modeW = 90.0f;
    QRectF multiRect(10, contentY, modeW, topBarH);
    QRectF singleRect(multiRect.right() + 4.0f, contentY, 74.0f, topBarH);
    float verW = 60.0f;
    QRectF verRect(10 + contentW - verW, contentY, verW, topBarH);

    if (multiRect.contains(localX, localY)) {
        node->setProperty("threed_mode", "multiview_to_3d");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }
    if (singleRect.contains(localX, localY)) {
        node->setProperty("threed_mode", "image_to_3d");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }
    if (verRect.contains(localX, localY)) {
        const auto &list = Services::Tripo::models();
        const auto current = Services::Tripo::normalizeModel(QString::fromStdString(node->getProperty("threed_model_version", Services::Tripo::kDefaultModel)));
        size_t index = 0;
        while (index < list.size() && current != QLatin1String(list[index].id)) ++index;
        std::string nextVer = list[(index + 1) % list.size()].id;
        node->setProperty("threed_model_version", nextVer);
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    // 2. Navigation Tabs (preview3d / rendered / settings)
    float tabY = contentY + topBarH + 6.0f;
    float tabH = 24.0f;
    float tabW = (contentW - 8.0f) / 3.0f;

    const char *tabs[3] = {"preview3d", "rendered", "settings"};
    for (int t = 0; t < 3; ++t) {
        QRectF tr(10 + t * (tabW + 4.0f), tabY, tabW, tabH);
        if (tr.contains(localX, localY)) {
            node->setProperty("threed_tab", tabs[t]);
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
    }

    // 3. Tab Body
    std::string activeTab = node->getProperty("threed_tab", "preview3d");
    float bodyY = tabY + tabH + 6.0f;
    float bottomH = 76.0f;
    bool isMulti = (node->getProperty("threed_mode", "multiview_to_3d") == "multiview_to_3d");

    if (activeTab == "preview3d") {
        float slotsH = 150.0f;
        if (isMulti) {
            float slotW = (contentW - 6.0f) * 0.5f;
            float slotH = (slotsH - 6.0f) * 0.5f;
            const char *slotKeys[4] = {"front", "left", "back", "right"};
            int rows[4] = {0, 0, 1, 1};
            int cols[4] = {0, 1, 0, 1};

            for (int i = 0; i < 4; ++i) {
                float sx = 10 + cols[i] * (slotW + 6.0f);
                float sy = bodyY + rows[i] * (slotH + 6.0f);
                QRectF sr(sx, sy, slotW, slotH);

                if (sr.contains(localX, localY)) {
                    // Check clear button [x]
                    QRectF clrR(sx + slotW - 16.0f, sy + 3.0f, 13.0f, 13.0f);
                    if (clrR.contains(localX, localY)) {
                        node->setProperty(std::string("threed_") + slotKeys[i] + "_path", "");
                        if (i == 0)
                            node->setImagePathA("");
                        node->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                        update();
                        return;
                    }
                    // Choose image file
                    QString file =
                        QFileDialog::getOpenFileName(this, QString("Select %1 View Image").arg(slotKeys[i]), Services::StoragePaths::directory(Services::StoragePaths::Category::Images), "Images (*.png *.jpg *.jpeg *.webp)");
                    if (!file.isEmpty()) {
                        node->setProperty(std::string("threed_") + slotKeys[i] + "_path", file.toStdString());
                        if (i == 0)
                            node->setImagePathA(file.toStdString());
                        node->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                        update();
                    }
                    return;
                }
            }
        } else {
            // Single slot
            QRectF singleSlot(10, bodyY, contentW, slotsH);
            if (singleSlot.contains(localX, localY)) {
                QString file = QFileDialog::getOpenFileName(this, "Select Image for 3D Generation", Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
                                                            "Images (*.png *.jpg *.jpeg *.webp)");
                if (!file.isEmpty()) {
                    node->setProperty("threed_front_path", file.toStdString());
                    node->setImagePathA(file.toStdString());
                    node->markDirty();
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                    update();
                }
                return;
            }
        }

        // Prompt box
        float promptY = bodyY + slotsH + 6.0f;
        float promptH = 44.0f;
        QRectF promptBox(10, promptY, contentW, promptH);
        if (promptBox.contains(localX, localY)) {
            startInNodeTextEdit(node, "threed_prompt", QPointF(localX, localY));
            return;
        }
    } else if (activeTab == "settings") {
        float rowY = bodyY + 8.0f;
        float rowH = 22.0f;
        float marginX = 18.0f;

        // Texture toggle
        QRectF texPill(marginX, rowY, 110, rowH);
        if (texPill.contains(localX, localY)) {
            bool cur = (node->getProperty("threed_texture", "true") == "true");
            node->setProperty("threed_texture", cur ? "false" : "true");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }

        // PBR toggle
        QRectF pbrPill(texPill.right() + 8.0f, rowY, 110, rowH);
        if (pbrPill.contains(localX, localY)) {
            bool cur = (node->getProperty("threed_pbr", "true") == "true");
            node->setProperty("threed_pbr", cur ? "false" : "true");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }

        // Quality
        rowY += rowH + 8.0f;
        float qx = marginX + 85.0f;
        for (const auto &q : {std::string("standard"), std::string("detailed")}) {
            QRectF qr(qx, rowY, 70, rowH);
            if (qr.contains(localX, localY)) {
                node->setProperty("threed_texture_quality", q);
                node->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return;
            }
            qx += 74.0f;
        }

        // Quad Mesh
        rowY += rowH + 8.0f;
        QRectF quadPill(marginX, rowY, 110, rowH);
        if (quadPill.contains(localX, localY)) {
            bool cur = (node->getProperty("threed_quad_mesh", "false") == "true");
            node->setProperty("threed_quad_mesh", cur ? "false" : "true");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return;
        }
    }

    // 4. Bottom Controls: Generate / Cancel / 3D Inspector
    float btmY = nh - bottomH - 8.0f;
    float progH = 18.0f;
    float btnY = btmY + progH + 6.0f;
    float btnH = 28.0f;

    std::string modelUrl = node->getProperty("threed_model_url", "");
    float genW = modelUrl.empty() ? contentW : (contentW - 8.0f) * 0.5f;
    QRectF genBtn(10, btnY, genW, btnH);

    if (genBtn.contains(localX, localY)) {
        std::string status = node->getProperty("threed_status", "idle");
        if (status == "uploading" || status == "queued" || status == "running") {
            std::string taskId = node->getProperty("threed_task_id", "");
            if (!taskId.empty()) {
                Services::TripoClient::instance().cancelTask(QString::fromStdString(taskId));
            }
            node->setProperty("threed_status", "cancelled");
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("3D generation cancelled");
        } else {
            triggerThreeDGenerate(node);
        }
        return;
    }

    if (!modelUrl.empty()) {
        float inspectW = contentW - genW - 8.0f;
        QRectF inspectBtn(genBtn.right() + 8.0f, btnY, inspectW, btnH);
        if (inspectBtn.contains(localX, localY)) {
            auto *modal = new UI::ThreeDViewerModal(QString::fromStdString(modelUrl),
                                                    QString::fromStdString(node->getOutputImagePath()), this);
            modal->show();
            return;
        }
    }
}

void CanvasWidget::triggerThreeDGenerate(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;

    Services::TripoGenerateRequest req;
    req.mode = QString::fromStdString(node->getProperty("threed_mode", "multiview_to_3d"));
    req.frontImagePath =
        QString::fromStdString(node->getProperty("threed_front_path", node->getImagePathA()));
    req.leftImagePath = QString::fromStdString(node->getProperty("threed_left_path", ""));
    req.backImagePath = QString::fromStdString(node->getProperty("threed_back_path", ""));
    req.rightImagePath = QString::fromStdString(node->getProperty("threed_right_path", ""));
    req.modelVersion = QString::fromStdString(node->getProperty("threed_model_version", Services::Tripo::kDefaultModel));
    req.texture = (node->getProperty("threed_texture", "true") == "true");
    req.pbr = (node->getProperty("threed_pbr", "true") == "true");
    req.textureQuality = QString::fromStdString(node->getProperty("threed_texture_quality", "standard"));
    req.textureAlignment =
        QString::fromStdString(node->getProperty("threed_texture_alignment", "original_image"));
    req.quadMesh = (node->getProperty("threed_quad_mesh", "false") == "true");

    std::string prompt = node->getProperty("threed_prompt", "");
    if (prompt.empty())
        prompt = node->getContentText();
    req.prompt = QString::fromStdString(prompt);

    if (req.mode == "multiview_to_3d" && req.frontImagePath.isEmpty()) {
        emit statusMessageChanged("Error: Front view image is required for Multiview 3D generation");
        return;
    }
    if (req.mode == "image_to_3d" && req.frontImagePath.isEmpty()) {
        emit statusMessageChanged("Error: Input image is required for Image to 3D generation");
        return;
    }

    node->setProperty("threed_status", "uploading");
    node->setProperty("threed_progress", "5");
    node->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
    emit statusMessageChanged("Uploading images to Tripo AI for 3D generation...");

    Canvas::EntityId nodeId = node->getId();
    Services::TripoClient::instance().startGeneration(
        req,
        [this, nodeId](int progress, const QString &statusMsg) {
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(nodeId));
            if (!n)
                return;
            n->setProperty("threed_status", statusMsg.toLower().toStdString());
            n->setProperty("threed_progress", std::to_string(progress));
            n->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
            update();
            emit statusMessageChanged(QString("3D Generation: %1 (%2%)").arg(statusMsg).arg(progress));
        },
        [this, nodeId](bool success, const Services::TripoTaskResult &result) {
            auto n = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(nodeId));
            if (!n)
                return;
            if (success && !result.output.modelUrl.isEmpty()) {
                n->setProperty("threed_status", "success");
                n->setProperty("threed_progress", "100");
                n->setProperty("threed_model_url", result.output.modelUrl.toStdString());
                n->setProperty("threed_task_id", result.taskId.toStdString());
                if (!result.output.renderedImageUrl.isEmpty()) {
                    n->setOutputImagePath(result.output.renderedImageUrl.toStdString());
                }
                n->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
                update();
                emit statusMessageChanged("3D Generation completed successfully!");
            } else {
                n->setProperty("threed_status", "failed");
                n->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(nodeId);
                update();
                emit statusMessageChanged(QString("3D Generation failed: %1").arg(result.errorMessage));
            }
        });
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
