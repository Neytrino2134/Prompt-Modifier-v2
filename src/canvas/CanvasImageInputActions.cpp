#include "CanvasWidgetSupport.h"
#include "ImageInputLayout.h"

namespace UI {

void CanvasWidget::sendImageInputSingleCropToNote(const std::shared_ptr<Canvas::NodeEntity> &node) {
    sendImageInputToNote(node, 1);
}

void CanvasWidget::sendImageInputFramesToNote(const std::shared_ptr<Canvas::NodeEntity> &node) {
    sendImageInputToNote(node, 2);
}

void CanvasWidget::sendImageInputToNote(const std::shared_ptr<Canvas::NodeEntity> &node, int mode) {
    if (!node)
        return;
    auto config = *node;
    config.setImageInputMode(mode);
    const auto result = Services::ImageInputService::prepare(
        config, QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/input-assets");
    if (!result.error.isEmpty()) {
        emit statusMessageChanged(result.error);
        return;
    }
    auto note = Canvas::NodeFactory::createNoteNode(
        m_scene.generateId(), node->getBounds().x + node->getBounds().width + 40, node->getBounds().y);
    Core::Text::NoteNodeState state;
    state.text = "Images from " + node->getTitle();
    state.activeTab = "reference";
    for (const auto &frame : result.frames) {
        Core::Text::NoteReferenceItem item;
        item.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
        item.image = frame.path.toStdString();
        item.caption = QString("Frame #%1").arg(frame.frame).toStdString();
        state.references.push_back(item);
    }
    state.saveToNode(*note);
    m_scene.addEntity(note);
    m_scene.select(note->getId());
    update();
    emit statusMessageChanged(
        QString("Sent %1 original-resolution images to Note").arg(result.frames.size()));
}

bool CanvasWidget::handleImageInputBodyPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode, float localX,
                                             float localY, QMouseEvent *event,
                                             const Canvas::Point2D &worldPos) {
    Canvas::ImageInputLayout layout(*hitNode);
    int curMode = hitNode->getImageInputMode();
    int rows = hitNode->getGridRows();
    int cols = hitNode->getGridCols();
    QPointF pt(localX, localY);

    // 1. Check Mode Tabs Click (4 large cards)
    int clickedTab = layout.modeTabAt(pt);
    if (clickedTab >= 0) {
        int targetMode = Canvas::ImageInputLayout::tabIndexToMode(clickedTab);
        hitNode->setImageInputMode(targetMode);
        hitNode->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
        update();
        emit statusMessageChanged(QString("Switched ImageInput to mode %1").arg(targetMode));
        return true;
    }

    // 2. Options Switches
    if (layout.toggleIncludeOriginal().contains(pt)) {
        hitNode->setIncludeOriginal(!hitNode->isIncludeOriginal());
        hitNode->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
        update();
        emit statusMessageChanged(hitNode->isIncludeOriginal() ? "Included original image" : "Excluded original image");
        return true;
    }

    if (layout.toggleBorderThickness().contains(pt)) {
        const bool enabled = !hitNode->isBorderThicknessEnabled();
        if (enabled) {
            bool ok = false;
            const int width = QInputDialog::getInt(
                this, "Grid gutters", "Gutter width in original-image pixels:",
                QString::fromStdString(hitNode->getImageInputSetting("grid_border_width", "2")).toInt(),
                0, 200, 1, &ok);
            if (!ok) return true;
            hitNode->setImageInputSetting("grid_border_width", std::to_string(width));
        }
        hitNode->setBorderThicknessEnabled(enabled);
        hitNode->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
        update();
        return true;
    }

    // 3. Asset Set Row & Actions
    if (layout.assetNameInputBox().contains(pt)) {
        bool ok = false;
        QString curName = QString::fromStdString(hitNode->getAssetName());
        QString newName = QInputDialog::getText(
            this, "Asset Name", "Enter asset name prefix:", QLineEdit::Normal, curName, &ok);
        if (ok && !newName.trimmed().isEmpty()) {
            hitNode->setAssetName(newName.trimmed().toStdString());
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
        }
        return true;
    }

    if (layout.btnDownloadZip().contains(pt)) {
        std::string imgP = hitNode->getImagePathA();
        if (!imgP.empty() && QFile::exists(QString::fromStdString(imgP))) {
            QString defZip = QString("assets_%1.zip").arg(hitNode->getId());
            QString zipDest = Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Zip, defZip);
            if (!zipDest.isEmpty()) {
                const auto prepared = Services::ImageInputService::prepare(
                    *hitNode, QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/input-assets");
                if (!prepared.error.isEmpty()) {
                    emit statusMessageChanged(prepared.error);
                    return true;
                }
                const auto res = Services::exportFramesZip(prepared.frames, zipDest);
                emit statusMessageChanged(
                    res.error.isEmpty()
                        ? QString("Exported %1 slices to ZIP: %2").arg(res.count).arg(zipDest)
                        : QString("Exported %1 slices. %2").arg(res.count).arg(res.error));
            }
        }
        return true;
    }

    if (layout.btnSendToNote().contains(pt)) {
        if (curMode == 1) {
            sendImageInputSingleCropToNote(hitNode);
        } else if (curMode == 2) {
            sendImageInputFramesToNote(hitNode);
        } else {
            QString aName = QString::fromStdString(hitNode->getAssetName());
            auto slices = hitNode->computeGridSliceRects();
            Canvas::EntityId noteId = m_scene.generateId();
            auto noteNode = Canvas::NodeFactory::createNoteNode(
                noteId, hitNode->getBounds().x + hitNode->getBounds().width + 40.0f,
                hitNode->getBounds().y);

            Core::Text::NoteNodeState noteState;
            noteState.text =
                QString("# Asset Pack: %1\n- Grid Size: %2x%3 (%4 slices)\n- Include Original: %5\n")
                    .arg(aName)
                    .arg(cols)
                    .arg(rows)
                    .arg(slices.size())
                    .arg(hitNode->isIncludeOriginal() ? "Yes" : "No")
                    .toStdString();
            noteState.activeTab = "reference";

            std::string imgP = hitNode->getImagePathA();
            if (!imgP.empty() && QFile::exists(QString::fromStdString(imgP))) {
                QImage srcImg(QString::fromStdString(imgP));
                QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
                for (size_t i = 0; i < slices.size(); ++i) {
                    QRectF normR = slices[i].first;
                    int sx = std::clamp(static_cast<int>(normR.x() * srcImg.width()), 0, srcImg.width() - 1);
                    int sy = std::clamp(static_cast<int>(normR.y() * srcImg.height()), 0, srcImg.height() - 1);
                    int sw = std::clamp(static_cast<int>(normR.width() * srcImg.width()), 1, srcImg.width() - sx);
                    int sh = std::clamp(static_cast<int>(normR.height() * srcImg.height()), 1, srcImg.height() - sy);
                    QImage sub = srcImg.copy(sx, sy, sw, sh);
                    QString sPath = tmpDir + QString("/slice_%1_%2.png").arg(hitNode->getId()).arg(i + 1);
                    sub.save(sPath, "PNG");

                    Core::Text::NoteReferenceItem item;
                    item.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
                    item.image = sPath.toStdString();
                    item.caption = slices[i].second.toStdString();
                    noteState.references.push_back(item);
                }
            }

            noteState.saveToNode(*noteNode);
            m_scene.addEntity(noteNode);
            m_scene.clearSelection();
            noteNode->setSelected(true);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(noteId);
            update();
            emit statusMessageChanged(QString("Created Note node with %1 grid slice references").arg(noteState.references.size()));
        }
        return true;
    }

    // 4. Settings Panel Controls (curMode)
    if (curMode == 3) {
        // Grid / Custom divider toggle
        if (layout.gridModeToggle().contains(pt)) {
            const bool enabled = !hitNode->isCustomDividersEnabled();
            if (enabled) {
                QJsonObject values;
                for (const auto &[key, count] : std::vector<std::pair<QString, int>>{
                         {"grid_col_dividers", hitNode->getGridCols() - 1},
                         {"grid_row_dividers", hitNode->getGridRows() - 1}}) {
                    if (count == 0) {
                        values[key] = QJsonArray{};
                        continue;
                    }
                    QStringList defaults;
                    for (int i = 1; i <= count; ++i)
                        defaults << QString::number(double(i) / (count + 1), 'f', 3);
                    bool ok = false;
                    const auto text = QInputDialog::getText(
                        this, "Custom grid dividers",
                        QString("%1: enter %2 split positions between 0 and 1, separated by commas")
                            .arg(key == "grid_col_dividers" ? "Columns" : "Rows")
                            .arg(count),
                        QLineEdit::Normal, defaults.join(", "), &ok);
                    if (!ok) return true;
                    const auto parts = text.split(',', Qt::SkipEmptyParts);
                    QJsonArray cuts;
                    double previous = 0;
                    if (parts.size() != count) {
                        emit statusMessageChanged("Divider count does not match the grid.");
                        return true;
                    }
                    for (const auto &part : parts) {
                        bool valid = false;
                        const auto value = part.trimmed().toDouble(&valid);
                        if (!valid || value <= previous || value >= 1) {
                            emit statusMessageChanged("Divider positions must increase and lie between 0 and 1.");
                            return true;
                        }
                        cuts.append(value);
                        previous = value;
                    }
                    values[key] = cuts;
                }
                for (auto i = values.begin(); i != values.end(); ++i)
                    hitNode->setImageInputSetting(
                        i.key().toStdString(),
                        QJsonDocument(i.value().toArray()).toJson(QJsonDocument::Compact).toStdString());
            }
            hitNode->setCustomDividersEnabled(enabled);
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return true;
        }

        // Rows [-] [+]
        if (layout.rowsMinusBtn().contains(pt)) {
            hitNode->setGridRows(std::max(1, rows - 1));
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return true;
        }
        if (layout.rowsPlusBtn().contains(pt)) {
            hitNode->setGridRows(std::min(10, rows + 1));
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return true;
        }

        // Cols [-] [+]
        if (layout.colsMinusBtn().contains(pt)) {
            hitNode->setGridCols(std::max(1, cols - 1));
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return true;
        }
        if (layout.colsPlusBtn().contains(pt)) {
            hitNode->setGridCols(std::min(10, cols + 1));
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return true;
        }

        // Quick row presets: 1x1, 1x2, 2x1, 2x2, 3x3, 4x4
        struct Preset { int r; int c; };
        std::vector<Preset> leftPresets = {{1, 1}, {1, 2}, {2, 1}, {2, 2}, {3, 3}, {4, 4}};
        for (int i = 0; i < 6; ++i) {
            if (layout.rowPresetBtn(i).contains(pt)) {
                hitNode->setGridRows(leftPresets[i].r);
                hitNode->setGridCols(leftPresets[i].c);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged(QString("Applied %1x%2 grid preset").arg(leftPresets[i].c).arg(leftPresets[i].r));
                return true;
            }
        }

        // Quick col presets: 2x3, 3x4, 4x3, 4x5, 5x5, Reset
        std::vector<Preset> rightPresets = {{2, 3}, {3, 4}, {4, 3}, {4, 5}, {5, 5}, {0, 0}};
        for (int i = 0; i < 6; ++i) {
            if (layout.colPresetBtn(i).contains(pt)) {
                if (rightPresets[i].r == 0) {
                    hitNode->setCropBounds(0.0f, 0.0f, 1.0f, 1.0f);
                    emit statusMessageChanged("Reset grid crop bounds");
                } else {
                    hitNode->setGridRows(rightPresets[i].r);
                    hitNode->setGridCols(rightPresets[i].c);
                    emit statusMessageChanged(QString("Applied %1x%2 grid preset").arg(rightPresets[i].c).arg(rightPresets[i].r));
                }
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
        }
    } else if (curMode == 2) {
        // Frames controls
        QRectF setPanel = layout.settingsPanel();
        float bY = setPanel.top() + 32.0f;
        float bW = (setPanel.width() - 24.0f - 18.0f) / 4.0f;
        QRectF bAdd(setPanel.left() + 12, bY, bW, 28.0f * layout.scale);
        QRectF bDup(setPanel.left() + 12 + (bW + 6), bY, bW, 28.0f * layout.scale);
        QRectF bDel(setPanel.left() + 12 + (bW + 6) * 2, bY, bW, 28.0f * layout.scale);
        QRectF bClr(setPanel.left() + 12 + (bW + 6) * 3, bY, bW, 28.0f * layout.scale);

        if (bAdd.contains(pt)) {
            hitNode->addFrame(QRectF(0.2f, 0.2f, 0.6f, 0.6f));
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            emit statusMessageChanged(QString("Added frame (%1 total)").arg(hitNode->getFrameItems().size()));
            return true;
        } else if (bDup.contains(pt)) {
            hitNode->duplicateSelectedFrame();
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            emit statusMessageChanged("Duplicated selected frame");
            return true;
        } else if (bDel.contains(pt)) {
            hitNode->deleteSelectedFrame();
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            emit statusMessageChanged("Deleted frame");
            return true;
        } else if (bClr.contains(pt)) {
            hitNode->clearAllFrames();
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            emit statusMessageChanged("Cleared all frames");
            return true;
        }
    } else if (curMode == 4) {
        // Batch Controls
        QRectF setPanel = layout.settingsPanel();
        QRectF navBox(setPanel.left() + 12, setPanel.top() + 32.0f, 130, 28.0f * layout.scale);
        QRectF bL(navBox.left(), navBox.top(), 26, navBox.height());
        QRectF bR(navBox.right() - 26, navBox.top(), 26, navBox.height());
        QRectF bAppAll(setPanel.right() - 170.0f, setPanel.top() + 32.0f, 158.0f, 28.0f * layout.scale);

        if (bL.contains(pt)) {
            auto bFiles = hitNode->getBatchFiles();
            if (!bFiles.empty()) {
                int cur = hitNode->getSelectedBatchIndex();
                int prev = std::max(0, cur - 1);
                hitNode->setSelectedBatchIndex(prev);
                hitNode->setImagePathA(bFiles[prev]);
                m_imageLoader.queueLoad(hitNode->getId(), bFiles[prev], true);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
            }
            return true;
        } else if (bR.contains(pt)) {
            auto bFiles = hitNode->getBatchFiles();
            if (!bFiles.empty()) {
                int cur = hitNode->getSelectedBatchIndex();
                int nxt = std::min(static_cast<int>(bFiles.size()) - 1, cur + 1);
                hitNode->setSelectedBatchIndex(nxt);
                hitNode->setImagePathA(bFiles[nxt]);
                m_imageLoader.queueLoad(hitNode->getId(), bFiles[nxt], true);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
            }
            return true;
        } else if (bAppAll.contains(pt)) {
            hitNode->applyCurrentGridToAll();
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            emit statusMessageChanged("Applied current grid settings to all batch images");
            return true;
        }
    } else if (curMode == 0 || curMode == 1) {
        // Crop aspect presets
        QRectF setPanel = layout.settingsPanel();
        struct CropPreset { QString label; float w; };
        std::vector<CropPreset> cPresets = {
            {"1:1", 42.0f}, {"16:9", 48.0f}, {"9:16", 48.0f}, {"4:3", 42.0f}, {"3:4", 42.0f}, {"Free", 48.0f}, {"Reset", 52.0f}
        };
        float cpx = setPanel.left() + 110.0f;
        for (size_t i = 0; i < cPresets.size(); ++i) {
            QRectF cpRect(cpx, setPanel.top() + 6.0f, cPresets[i].w, 26.0f * layout.scale);
            if (cpRect.contains(pt)) {
                if (i == 0) hitNode->setCropBounds(0.1f, 0.1f, 0.8f, 0.8f);
                else if (i == 1) hitNode->setCropBounds(0.05f, 0.2f, 0.9f, 0.506f);
                else if (i == 2) hitNode->setCropBounds(0.2f, 0.05f, 0.506f, 0.9f);
                else if (i == 3) hitNode->setCropBounds(0.05f, 0.15f, 0.9f, 0.675f);
                else if (i == 4) hitNode->setCropBounds(0.15f, 0.05f, 0.675f, 0.9f);
                else if (i == 6) hitNode->setCropBounds(0.0f, 0.0f, 1.0f, 1.0f);
                hitNode->setImageInputMode(1); // switch to crop mode
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
            cpx += cPresets[i].w + 6.0f;
        }
    }

    // 5. Central Image Box & Interactive Live Crop Dragging
    QRectF dropZone = layout.dropZone();

    // Check Floating action pill at bottom-right
    float pillX = dropZone.right() - 94.0f;
    float pillY = dropZone.bottom() - 26.0f;
    if (localX >= pillX && localX <= pillX + 86.0f && localY >= pillY && localY <= pillY + 20.0f) {
        float relPx = localX - pillX;
        if (relPx < 21) {
            std::string imgP = hitNode->getImagePathA();
            if (!imgP.empty()) {
                QImage img(QString::fromStdString(imgP));
                if (!img.isNull())
                    QApplication::clipboard()->setImage(img);
                emit statusMessageChanged("Image copied to clipboard");
            }
        } else if (relPx < 42) {
            openImageEditorForNode(hitNode);
        } else if (relPx < 63) {
            emit statusMessageChanged("AI Image Analysis started...");
        } else {
            hitNode->setSlicesDrawerExpanded(!hitNode->isSlicesDrawerExpanded());
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
        }
        return true;
    }

    // If no image loaded yet -> click to browse image file
    std::string imgPath = hitNode->getImagePathA();
    if (imgPath.empty() || !QFile::exists(QString::fromStdString(imgPath))) {
        if (dropZone.contains(localX, localY)) {
            QString selFile = QFileDialog::getOpenFileName(this, "Select Image", Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
                                                           "Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)");
            if (!selFile.isEmpty()) {
                hitNode->setImagePathA(selFile.toStdString());
                hitNode->setTitle(QFileInfo(selFile).fileName().toStdString());
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                m_imageLoader.queueLoad(hitNode->getId(), selFile.toStdString(), true);
                update();
                emit statusMessageChanged(QString("Loaded image: %1").arg(QFileInfo(selFile).fileName()));
            }
            return true;
        }
    }

    // Interactive Live Crop Dragging / Frame Selection hit test
    if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
        QImage imgFile(QString::fromStdString(imgPath));
        if (!imgFile.isNull()) {
            QImage scaled =
                imgFile.scaled(dropZone.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
            QRectF tr(dropZone.x() + (dropZone.width() - scaled.width()) * 0.5f,
                      dropZone.y() + (dropZone.height() - scaled.height()) * 0.5f, scaled.width(),
                      scaled.height());

            if (curMode == 2) {
                auto frames = hitNode->getFrames();
                int sIdx = hitNode->getSelectedFrameIndex();
                const float handleDist = 12.0f;

                // Check handles of selected frame first
                if (sIdx >= 0 && sIdx < static_cast<int>(frames.size())) {
                    QRectF curF = frames[sIdx];
                    float cx = tr.x() + curF.x() * tr.width();
                    float cy = tr.y() + curF.y() * tr.height();
                    float cw = curF.width() * tr.width();
                    float ch = curF.height() * tr.height();
                    int handle = -1;
                    if (std::abs(localX - cx) <= handleDist && std::abs(localY - cy) <= handleDist)
                        handle = 0;
                    else if (std::abs(localX - (cx + cw)) <= handleDist &&
                             std::abs(localY - cy) <= handleDist)
                        handle = 1;
                    else if (std::abs(localX - (cx + cw)) <= handleDist &&
                             std::abs(localY - (cy + ch)) <= handleDist)
                        handle = 2;
                    else if (std::abs(localX - cx) <= handleDist &&
                             std::abs(localY - (cy + ch)) <= handleDist)
                        handle = 3;
                    else if (std::abs(localY - cy) <= handleDist && localX >= cx && localX <= cx + cw)
                        handle = 4;
                    else if (std::abs(localY - (cy + ch)) <= handleDist && localX >= cx && localX <= cx + cw)
                        handle = 5;
                    else if (std::abs(localX - cx) <= handleDist && localY >= cy && localY <= cy + ch)
                        handle = 6;
                    else if (std::abs(localX - (cx + cw)) <= handleDist && localY >= cy && localY <= cy + ch)
                        handle = 7;
                    else if (localX >= cx && localX <= cx + cw && localY >= cy && localY <= cy + ch)
                        handle = 8;

                    if (handle >= 0) {
                        m_draggingCropNodeId = hitNode->getId();
                        m_draggingCropHandle = handle;
                        m_cropDragStartWorldPos = worldPos;
                        m_cropInitialBounds = curF;
                        return true;
                    }
                }

                // Check click to select another frame
                for (size_t i = 0; i < frames.size(); ++i) {
                    QRectF curF = frames[i];
                    float fx = tr.x() + curF.x() * tr.width();
                    float fy = tr.y() + curF.y() * tr.height();
                    float fw = curF.width() * tr.width();
                    float fh = curF.height() * tr.height();
                    if (localX >= fx && localX <= fx + fw && localY >= fy && localY <= fy + fh) {
                        hitNode->setSelectedFrameIndex(static_cast<int>(i));
                        m_draggingCropNodeId = hitNode->getId();
                        m_draggingCropHandle = 8; // Move
                        m_cropDragStartWorldPos = worldPos;
                        m_cropInitialBounds = curF;
                        hitNode->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                        update();
                        return true;
                    }
                }
            } else {
                if (curMode == 3) {
                    const auto cells = hitNode->computeGridSliceRects();
                    for (size_t i = 0; i < cells.size(); ++i) {
                        const auto &cell = cells[i].first;
                        QRectF sc(tr.x() + cell.x() * tr.width(), tr.y() + cell.y() * tr.height(),
                                  cell.width() * tr.width(), cell.height() * tr.height());
                        QRectF badge(sc.left() + 4, sc.top() + 4, 24, 16);
                        if (badge.contains(localX, localY) ||
                            ((event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) &&
                             sc.contains(localX, localY))) {
                            hitNode->toggleGridCellSelected(static_cast<int>(i));
                            hitNode->markDirty();
                            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                            update();
                            emit statusMessageChanged(QString("Toggled cell #%1 selection").arg(i + 1));
                            return true;
                        }
                    }
                }
                float cx = tr.x() + hitNode->getCropX() * tr.width();
                float cy = tr.y() + hitNode->getCropY() * tr.height();
                float cw = hitNode->getCropW() * tr.width();
                float ch = hitNode->getCropH() * tr.height();

                const float handleDist = 12.0f;
                int handle = -1;
                if (std::abs(localX - cx) <= handleDist && std::abs(localY - cy) <= handleDist)
                    handle = 0;
                else if (std::abs(localX - (cx + cw)) <= handleDist && std::abs(localY - cy) <= handleDist)
                    handle = 1;
                else if (std::abs(localX - (cx + cw)) <= handleDist &&
                         std::abs(localY - (cy + ch)) <= handleDist)
                    handle = 2;
                else if (std::abs(localX - cx) <= handleDist && std::abs(localY - (cy + ch)) <= handleDist)
                    handle = 3;
                else if (std::abs(localY - cy) <= handleDist && localX >= cx && localX <= cx + cw)
                    handle = 4;
                else if (std::abs(localY - (cy + ch)) <= handleDist && localX >= cx && localX <= cx + cw)
                    handle = 5;
                else if (std::abs(localX - cx) <= handleDist && localY >= cy && localY <= cy + ch)
                    handle = 6;
                else if (std::abs(localX - (cx + cw)) <= handleDist && localY >= cy && localY <= cy + ch)
                    handle = 7;
                else if (localX >= cx && localX <= cx + cw && localY >= cy && localY <= cy + ch)
                    handle = 8;

                if (handle >= 0) {
                    m_draggingCropNodeId = hitNode->getId();
                    m_draggingCropHandle = handle;
                    m_cropDragStartWorldPos = worldPos;
                    m_cropInitialBounds = QRectF(hitNode->getCropX(), hitNode->getCropY(),
                                                 hitNode->getCropW(), hitNode->getCropH());
                    return true;
                }
            }
        }
    }
    return false;
}

} // namespace UI
