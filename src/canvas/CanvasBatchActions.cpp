#include "CanvasWidgetSupport.h"
#include "BatchPreparePressContext.h"

namespace UI {

void CanvasWidget::showBatchPrepareMenu(const std::shared_ptr<Canvas::NodeEntity> &node,
                                        const QPoint &screenPos) {
    auto state = Core::Batch::BatchPrepareNodeState::fromNode(*node);
    QMenu menu(this);
    auto *grid = menu.addMenu("Grid and slicing settings");
    for (const auto &preset :
         {QString("2x2"), QString("1x4"), QString("1x3"), QString("1x2"), QString("2x1"), QString("3x1")})
        grid->addAction(preset, [&state, preset] { state.gridConfig.applyPreset(preset); });
    grid->addAction("Custom rows / columns", [this, &state] {
        bool ok = false;
        int cols = QInputDialog::getInt(this, "Grid", "Columns", state.gridConfig.cols, 1, 32, 1, &ok);
        if (!ok)
            return;
        int rows = QInputDialog::getInt(this, "Grid", "Rows", state.gridConfig.rows, 1, 32, 1, &ok);
        if (ok) {
            state.gridConfig.cols = cols;
            state.gridConfig.rows = rows;
            state.gridConfig.preset = "custom";
        }
    });
    grid->addAction("Gutter width", [this, &state] {
        bool ok = false;
        int value =
            QInputDialog::getInt(this, "Gutter", "Pixels", state.gridConfig.borderWidth, 0, 4096, 1, &ok);
        if (ok)
            state.gridConfig.borderWidth = value;
    });
    grid->addAction(state.gridConfig.enableBorder ? "Disable gutter" : "Enable gutter",
                    [&state] { state.gridConfig.enableBorder = !state.gridConfig.enableBorder; });
    grid->addAction(
        state.gridConfig.borderMode == "inner" ? "Gutter on all edges" : "Gutter on inner edges",
        [&state] { state.gridConfig.borderMode = state.gridConfig.borderMode == "inner" ? "all" : "inner"; });
    grid->addAction("Custom divider positions (0..1)", [this, &state] {
        for (bool columns : {true, false}) {
            auto &divs = columns ? state.gridConfig.colDividers : state.gridConfig.rowDividers;
            QStringList text;
            for (auto v : divs)
                text << QString::number(v);
            bool ok = false;
            auto input = QInputDialog::getText(this, "Dividers",
                                               columns ? "Column positions, comma-separated"
                                                       : "Row positions, comma-separated",
                                               QLineEdit::Normal, text.join(','), &ok);
            if (!ok)
                return;
            QVector<float> values;
            float previous = 0;
            bool valid = true;
            for (const auto &item : input.split(',', Qt::SkipEmptyParts)) {
                bool parsed = false;
                float v = item.trimmed().toFloat(&parsed);
                if (!parsed || !std::isfinite(v) || v <= previous || v >= 1) {
                    valid = false;
                    break;
                }
                values << v;
                previous = v;
            }
            if (!valid || (!values.isEmpty() &&
                           values.size() != (columns ? state.gridConfig.cols : state.gridConfig.rows) - 1)) {
                emit statusMessageChanged("Dividers must be ordered and match the grid dimensions");
                return;
            }
            divs = values;
        }
        state.gridConfig.customDividers = true;
    });
    grid->addAction("Crop bounds (normalized)", [this, &state] {
        bool ok = false;
        double x =
            QInputDialog::getDouble(this, "Bounds", "X (0..1)", state.gridConfig.bounds.x(), 0, 0.99, 3, &ok);
        if (!ok)
            return;
        double y =
            QInputDialog::getDouble(this, "Bounds", "Y (0..1)", state.gridConfig.bounds.y(), 0, 0.99, 3, &ok);
        if (!ok)
            return;
        double w = QInputDialog::getDouble(this, "Bounds", "Width", state.gridConfig.bounds.width(), 0.001,
                                           1 - x, 3, &ok);
        if (!ok)
            return;
        double h = QInputDialog::getDouble(this, "Bounds", "Height", state.gridConfig.bounds.height(), 0.001,
                                           1 - y, 3, &ok);
        if (ok)
            state.gridConfig.bounds = QRectF(x, y, w, h);
    });
    auto *views = menu.addMenu("Views: assign / transform / clear");
    for (const auto &key : {QString("front"), QString("back"), QString("left"), QString("right")}) {
        auto *slot = views->addMenu(key);
        slot->addAction("Assign selected slice", [&state, key] {
            if (state.selectedSliceIndex >= 0 && state.selectedSliceIndex < state.slicedImages.size())
                state.activeViews.setView(key, state.slicedImages[state.selectedSliceIndex]);
        });
        slot->addAction("Load view image...", [this, &state, key] {
            const auto path = QFileDialog::getOpenFileName(
                this, "View image",
                Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
                "Images (*.png *.jpg *.jpeg *.webp)");
            if (!path.isEmpty())
                state.activeViews.setView(key, path);
        });
        slot->addAction("Clear", [&state, key] { state.activeViews.setView(key, {}); });
        for (int operation = 0; operation < 3; ++operation)
            slot->addAction(operation == 0   ? "Rotate 90 degrees"
                            : operation == 1 ? "Flip horizontal"
                                             : "Flip vertical",
                            [this, &state, key, operation] {
                                QImage image(state.activeViews.getView(key));
                                if (image.isNull())
                                    return;
                                image = operation == 0 ? image.transformed(QTransform().rotate(90))
                                                       : image.mirrored(operation == 1, operation == 2);
                                const auto folder =
                                    QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
                                    "/batch_inputs";
                                QDir().mkpath(folder);
                                const auto path = folder + "/" +
                                                  QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
                                if (image.save(path, "PNG"))
                                    state.activeViews.setView(key, path);
                                else
                                    emit statusMessageChanged("Could not save transformed view");
                            });
        auto *swaps = slot->addMenu("Swap with");
        for (const auto &other : {QString("front"), QString("back"), QString("left"), QString("right")})
            if (other != key)
                swaps->addAction(other, [&state, key, other] {
                    const auto a = state.activeViews.getView(key);
                    state.activeViews.setView(key, state.activeViews.getView(other));
                    state.activeViews.setView(other, a);
                    const bool muted = state.mutedViews.isMuted(key);
                    state.mutedViews.setMuted(key, state.mutedViews.isMuted(other));
                    state.mutedViews.setMuted(other, muted);
                });
    }
    menu.addAction("Save active views as pack", [&state] { state.addPackFromActiveViews(); });
    menu.addAction("Duplicate active pack", [&state] { state.duplicatePack(state.activePackId); });
    menu.addAction("Delete active pack", [&state] { state.deletePack(state.activePackId); });
    menu.addAction("Remove selected input", [&state] {
        if (state.selectedInputIndex >= 0 && state.selectedInputIndex < state.inputImages.size())
            state.inputImages.removeAt(state.selectedInputIndex);
        state.selectedInputIndex =
            std::clamp(state.selectedInputIndex, 0, std::max(0, int(state.inputImages.size()) - 1));
    });
    menu.addAction("Enable pack range...", [this, &state] {
        bool ok = false;
        const auto range =
            QInputDialog::getText(this, "Pack range", "First-last (1-based)", QLineEdit::Normal, "1-2", &ok)
                .split('-');
        if (!ok || range.size() != 2)
            return;
        const int first = range[0].toInt(), last = range[1].toInt();
        if (first < 1 || last < first || last > int(state.packs.size()))
            return;
        state.setAllPacksEnabled(false);
        for (int i = first - 1; i < last; ++i)
            state.packs[i].enabled = true;
    });
    menu.addAction("Select failed packs only", [&state] {
        for (auto &p : state.packs)
            p.enabled = p.status == "failed";
    });
    menu.addAction("Export active pack ZIP...", [this, &state, node] {
        for (const auto &p : state.packs)
            if (p.id == state.activePackId) {
                const auto path = Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Zip,
                                                                     p.name + ".zip");
                if (path.isEmpty())
                    return;
                QString error;
                if (!Services::Batch3DExecutionService::exportBatchPacksZip({p}, state.assetBaseName, path,
                                                                            &error))
                    emit statusMessageChanged(error);
                else
                    node->setProperty("batch_zip_path", path.toStdString());
            }
    });
    menu.addAction("Recover durable batch checkpoint", [this, &state, node] {
        QString error;
        Core::Batch::BatchPrepareNodeState recovered;
        if (Services::Batch3DExecutionService::instance().loadCheckpoint(
                QString::fromStdString(node->getProperty("batch_checkpoint_id")), &recovered, &error))
            state = recovered;
        else
            emit statusMessageChanged(error);
    });
    menu.addAction("Remote task verified absent: reset uncertain active pack", [&state] {
        for (auto &p : state.packs)
            if (p.id == state.activePackId && p.status == "interrupted" && p.taskId.isEmpty()) {
                p.status = "queued";
                p.error.clear();
            }
    });
    menu.addAction("Inspect pack status / task ID", [this, &state] {
        for (const auto &p : state.packs)
            if (p.id == state.activePackId)
                QMessageBox::information(this, p.name,
                                         p.status + "\nRemote task: " + p.taskId + "\n" + p.error);
    });
    if (state.isBatchRunning) {
        for (auto *action : menu.actions())
            action->setEnabled(false);
        menu.addAction("Stop monitoring", [this, node] { triggerBatchPrepare3DBatch(node); });
    }
    const auto before = state.toJson();
    if (!menu.exec(screenPos))
        return;
    if (state.toJson() != before) {
        m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
    }
}

void CanvasWidget::handleBatchPrepareMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                                float localY, QMouseEvent *event) {
    if (!node || node->isCollapsed())
        return;

    BatchPreparePressContext context(*node);
    auto &state = context.state;
    const float nw = context.nw, nh = context.nh, contentY = context.contentY, topBarH = context.topBarH,
                contentW = context.contentW;
    if (state.isBatchRunning) {
        if (QRectF(nw * 0.75f, nh - 38, nw * 0.25f, 26).contains(localX, localY))
            triggerBatchPrepare3DBatch(node);
        return;
    }
    // 1. Top Bar Actions
    // Asset Name rename
    QRectF nameBadge(10.0f, contentY, 210.0f, topBarH);
    if (nameBadge.contains(localX, localY)) {
        bool ok = false;
        QString newName = QInputDialog::getText(this, "Asset Base Name",
                                                "Enter asset base name for packs:", QLineEdit::Normal,
                                                state.assetBaseName, &ok);
        if (ok && !newName.trimmed().isEmpty()) {
            state.assetBaseName = newName.trimmed();
            m_commandHistory.executeCommand(
                std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        }
        return;
    }

    // Auto-Assign toggle
    QRectF autoAssignBtn(228.0f, contentY, 110.0f, topBarH);
    if (autoAssignBtn.contains(localX, localY)) {
        state.autoSendToViews = !state.autoSendToViews;
        m_commandHistory.executeCommand(std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    // Bake original collections before disconnecting; unresolved inputs stay connected.
    QRectF bakeBtn(nw - 130, contentY, 120, topBarH);
    if (bakeBtn.contains(localX, localY)) {
        Commands::ChangeConnectionsCommand::Connections removed;
        const auto connections = m_scene.getConnectionsForNode(node->getId());
        for (const auto &c : connections) {
            if (c->getToNodeId() != node->getId())
                continue;
            auto source =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(c->getFromNodeId()));
            if (!source)
                continue;
            QStringList images;
            const auto handle = c->getFromPortId();
            if (source->getKind() == Canvas::NodeKind::BatchPrepare) {
                const auto upstream = Core::Batch::BatchPrepareNodeState::fromNode(*source);
                if (handle.starts_with("out_") && handle != "out_multiview")
                    images << upstream.activeViews.getView(QString::fromStdString(handle.substr(4)));
                else
                    for (const auto &key :
                         {QString("front"), QString("back"), QString("left"), QString("right")})
                        if (!upstream.mutedViews.isMuted(key))
                            images << upstream.activeViews.getView(key);
            } else {
                const auto &outputs = source->getEditorOutputImages();
                for (const auto &path : outputs)
                    images << QString::fromStdString(path);
                if (images.isEmpty())
                    for (const auto &path : source->getGeneratedSlicePaths())
                        images << QString::fromStdString(path);
                if (images.isEmpty())
                    images << QString::fromStdString(source->getOutputImagePath().empty()
                                                         ? source->getImagePathA()
                                                         : source->getOutputImagePath());
                if (handle == "out_image" && images.size() > 1)
                    images = {images.first()};
            }
            bool resolved = false;
            for (const auto &image : images)
                if (QFileInfo(image).isFile()) {
                    resolved = true;
                    if (!state.inputImages.contains(image))
                        state.inputImages.append(image);
                }
            if (resolved)
                removed.push_back(c);
        }
        auto command = std::make_unique<Commands::CompositeCommand>("Bake Inputs / Disconnect");
        if (!removed.empty())
            command->add(std::make_unique<Commands::ChangeConnectionsCommand>(&m_scene, std::move(removed)));
        command->add(std::make_unique<Commands::BatchPrepareSettingsCommand>(node, state));
        m_commandHistory.executeCommand(std::move(command));
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    if (handleBatchInputsPress(node, localX, localY, event, context))
        return;
    if (handleBatchSlicePress(node, localX, localY, event, context))
        return;
    if (handleBatchViewsPress(node, localX, localY, event, context))
        return;
    if (handleBatchPacksPress(node, localX, localY, event, context))
        return;
}

} // namespace UI
