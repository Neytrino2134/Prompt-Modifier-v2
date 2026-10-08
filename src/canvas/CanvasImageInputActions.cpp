#include "CanvasWidgetSupport.h"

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
    const float hdrH = hitNode->getHeaderHeight();
    const float w = static_cast<float>(width());
    float nw = hitNode->getBounds().width;
    float nh = hitNode->getBounds().height;
    float contentW = nw - 20.0f;
    int curMode = hitNode->getImageInputMode();
    int rows = hitNode->getGridRows();
    int cols = hitNode->getGridCols();

    float tabsY = hdrH + 6.0f;
    float tabsH = 26.0f;

    // 1. Check Mode Tabs Click
    if (localY >= tabsY && localY <= tabsY + tabsH) {
        float tabCurX = 10.0f;
        struct ModeTab {
            int id;
            float width;
        };
        std::vector<ModeTab> tabs = {{0, 62.0f}, {1, 90.0f}, {2, 108.0f}, {3, 94.0f}, {4, 64.0f}};
        for (const auto &t : tabs) {
            if (localX >= tabCurX && localX <= tabCurX + t.width) {
                hitNode->setImageInputMode(t.id);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged(QString("Switched ImageInput to mode %1").arg(t.id));
                return true;
            }
            tabCurX += t.width + 4.0f;
        }
    }

    // 2. Check Control Toolstrip Click
    float ctrlY = tabsY + tabsH + 6.0f;
    float ctrlH = (curMode == 3)
                      ? 78.0f
                      : ((curMode == 2) ? 76.0f : ((curMode == 4) ? 54.0f : ((curMode > 0) ? 28.0f : 0.0f)));

    if (curMode == 3 && localY >= ctrlY && localY <= ctrlY + ctrlH) {
        float row1Y = ctrlY + 5.0f;
        float row2Y = ctrlY + 28.0f;
        float row3Y = ctrlY + 52.0f;

        // Row 1: Steppers [-] N [+]
        if (localY >= row1Y && localY <= row1Y + 20.0f) {
            // Rows [-] (88, 18), [+] (130, 18)
            if (localX >= 88 && localX <= 106) {
                hitNode->setGridRows(std::max(1, rows - 1));
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            } else if (localX >= 130 && localX <= 148) {
                hitNode->setGridRows(std::min(10, rows + 1));
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
            // Cols [-] (238, 18), [+] (280, 18)
            if (localX >= 238 && localX <= 256) {
                hitNode->setGridCols(std::max(1, cols - 1));
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            } else if (localX >= 280 && localX <= 298) {
                hitNode->setGridCols(std::min(10, cols + 1));
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
        }

        // Row 2: Presets
        if (localY >= row2Y && localY <= row2Y + 20.0f) {
            struct PresetItem {
                int r;
                int c;
                float w;
            };
            std::vector<PresetItem> presets = {{1, 2, 28.0f}, {1, 3, 28.0f}, {2, 1, 28.0f}, {2, 2, 28.0f},
                                               {3, 3, 28.0f}, {3, 4, 28.0f}, {4, 3, 28.0f}, {4, 4, 28.0f},
                                               {4, 5, 28.0f}, {5, 4, 28.0f}, {5, 5, 28.0f}, {0, 0, 76.0f}};
            float px = 16.0f;
            for (const auto &pr : presets) {
                if (localX >= px && localX <= px + pr.w) {
                    if (pr.r == 0) {
                        hitNode->setCropBounds(0.0f, 0.0f, 1.0f, 1.0f);
                        emit statusMessageChanged("Reset grid crop bounds");
                    } else {
                        hitNode->setGridRows(pr.r);
                        hitNode->setGridCols(pr.c);
                        emit statusMessageChanged(QString("Applied %1x%2 grid preset").arg(pr.c).arg(pr.r));
                    }
                    hitNode->markDirty();
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                    update();
                    return true;
                }
                px += pr.w + 3.0f;
            }
        }

        // Row 3: Checkboxes
        if (localY >= row3Y && localY <= row3Y + 20.0f) {
            if (localX >= 16 && localX <= 140) {
                const bool enabled = !hitNode->isBorderThicknessEnabled();
                if (enabled) {
                    bool ok = false;
                    const int width = QInputDialog::getInt(
                        this, "Grid gutters", "Gutter width in original-image pixels:",
                        QString::fromStdString(hitNode->getImageInputSetting("grid_border_width", "2"))
                            .toInt(),
                        0, 200, 1, &ok);
                    if (!ok)
                        return true;
                    hitNode->setImageInputSetting("grid_border_width", std::to_string(width));
                }
                hitNode->setBorderThicknessEnabled(enabled);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
            if (localX >= 150 && localX <= 330) {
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
                        if (!ok)
                            return true;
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
                                emit statusMessageChanged(
                                    "Divider positions must increase and lie between 0 and 1.");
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
        }
    } else if (curMode == 1 && localY >= ctrlY && localY <= ctrlY + ctrlH) {
        // Single Crop Presets
        if (localX >= 16 && localX <= 50) {
            hitNode->setCropBounds(0.1f, 0.1f, 0.8f, 0.8f);
        } else if (localX >= 54 && localX <= 92) {
            hitNode->setCropBounds(0.05f, 0.2f, 0.9f, 0.506f);
        } else if (localX >= 96 && localX <= 134) {
            hitNode->setCropBounds(0.2f, 0.05f, 0.506f, 0.9f);
        } else if (localX >= 138 && localX <= 172) {
            hitNode->setCropBounds(0.05f, 0.15f, 0.9f, 0.675f);
        } else if (localX >= 176 && localX <= 210) {
            hitNode->setCropBounds(0.15f, 0.05f, 0.675f, 0.9f);
        } else if (localX >= 214 && localX <= 282) { /* Free */
        } else if (localX >= 286 && localX <= 338) {
            hitNode->setCropBounds(0.0f, 0.0f, 1.0f, 1.0f);
        }
        hitNode->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
        update();
        return true;
    } else if (curMode == 2 && localY >= ctrlY && localY <= ctrlY + ctrlH) {
        // Multiple Frames Controls (3 Rows)
        float row1Y = ctrlY + 4.0f;
        float row2Y = ctrlY + 28.0f;
        float row3Y = ctrlY + 52.0f;

        if (localY >= row1Y && localY <= row1Y + 22.0f) {
            // Row 1: Actions & Layout Presets
            if (localX >= 14 && localX <= 99) {
                hitNode->addFrame(QRectF(0.2f, 0.2f, 0.6f, 0.6f));
                emit statusMessageChanged(
                    QString("Added frame (%1 total)").arg(hitNode->getFrameItems().size()));
            } else if (localX >= 103 && localX <= 178) {
                hitNode->duplicateSelectedFrame();
                emit statusMessageChanged("Duplicated selected frame");
            } else if (localX >= 182 && localX <= 242) {
                hitNode->deleteSelectedFrame();
                emit statusMessageChanged("Deleted frame");
            } else if (localX >= 246 && localX <= 296) {
                hitNode->clearAllFrames();
                emit statusMessageChanged("Cleared all frames");
            } else if (localX >= 350 && localX <= 372) {
                hitNode->applyFramesPresetLayout(1, 2);
                emit statusMessageChanged("Applied 1×2 frames layout");
            } else if (localX >= 374 && localX <= 396) {
                hitNode->applyFramesPresetLayout(1, 3);
                emit statusMessageChanged("Applied 1×3 frames layout");
            } else if (localX >= 398 && localX <= 420) {
                hitNode->applyFramesPresetLayout(2, 1);
                emit statusMessageChanged("Applied 2×1 frames layout");
            } else if (localX >= 422 && localX <= 444) {
                hitNode->applyFramesPresetLayout(2, 2);
                emit statusMessageChanged("Applied 2×2 frames layout");
            }
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return true;
        } else if (localY >= row2Y && localY <= row2Y + 22.0f) {
            // Row 2: Selected Frame Dimensions & Aspect Ratios
            auto fItems = hitNode->getFrameItems();
            int sIdx = hitNode->getSelectedFrameIndex();
            if (sIdx >= 0 && sIdx < static_cast<int>(fItems.size())) {
                float curW = fItems[sIdx].rect.width();
                float curH = fItems[sIdx].rect.height();
                if (localX >= 86 && localX <= 102) {
                    hitNode->updateSelectedFrameDimensions(curW - 0.05f, curH);
                } else if (localX >= 128 && localX <= 144) {
                    hitNode->updateSelectedFrameDimensions(curW + 0.05f, curH);
                } else if (localX >= 148 && localX <= 164) {
                    hitNode->updateSelectedFrameDimensions(curW, curH - 0.05f);
                } else if (localX >= 190 && localX <= 206) {
                    hitNode->updateSelectedFrameDimensions(curW, curH + 0.05f);
                } else if (localX >= 212 && localX <= 238) {
                    hitNode->applyAspectToSelectedFrame("1:1");
                } else if (localX >= 241 && localX <= 271) {
                    hitNode->applyAspectToSelectedFrame("16:9");
                } else if (localX >= 274 && localX <= 304) {
                    hitNode->applyAspectToSelectedFrame("9:16");
                } else if (localX >= 307 && localX <= 333) {
                    hitNode->applyAspectToSelectedFrame("4:3");
                } else if (localX >= 336 && localX <= 362) {
                    hitNode->applyAspectToSelectedFrame("3:4");
                } else if (localX >= 365 && localX <= 401) {
                    hitNode->applyAspectToSelectedFrame("full");
                }
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
            }
            return true;
        } else if (localY >= row3Y && localY <= row3Y + 22.0f) {
            // Row 3: Sub-Grid Division for Selected Frame
            auto fItems = hitNode->getFrameItems();
            int sIdx = hitNode->getSelectedFrameIndex();
            if (sIdx >= 0 && sIdx < static_cast<int>(fItems.size())) {
                int curCols = fItems[sIdx].cols;
                int curRows = fItems[sIdx].rows;
                if (localX >= 130 && localX <= 146) {
                    hitNode->updateSelectedFrameGrid(std::max(1, curCols - 1), curRows);
                } else if (localX >= 168 && localX <= 184) {
                    hitNode->updateSelectedFrameGrid(std::min(20, curCols + 1), curRows);
                } else if (localX >= 236 && localX <= 252) {
                    hitNode->updateSelectedFrameGrid(curCols, std::max(1, curRows - 1));
                } else if (localX >= 274 && localX <= 290) {
                    hitNode->updateSelectedFrameGrid(curCols, std::min(20, curRows + 1));
                } else if (localX >= 374 && localX <= 442) {
                    hitNode->updateSelectedFrameGrid(1, 1);
                }
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
            }
            return true;
        }
    } else if (curMode == 4 && localY >= ctrlY && localY <= ctrlY + ctrlH) {
        // Batch Controls
        if (localY <= ctrlY + 26.0f) {
            // Row 1: Submode & Add / Clear
            if (localX >= 16 && localX <= 101) {
                hitNode->setBatchSubMode(0);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            } else if (localX >= 105 && localX <= 190) {
                hitNode->setBatchSubMode(1);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            } else if (localX >= 200 && localX <= 315) {
                QStringList files = QFileDialog::getOpenFileNames(
                    this, "Select Batch Images", Services::StoragePaths::directory(Services::StoragePaths::Category::Images), "Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)");
                if (!files.isEmpty()) {
                    for (const auto &f : files) {
                        hitNode->addBatchFile(f.toStdString());
                    }
                    if (hitNode->getImagePathA().empty() && !files.isEmpty()) {
                        hitNode->setImagePathA(files[0].toStdString());
                        m_imageLoader.queueLoad(hitNode->getId(), files[0].toStdString(), true);
                    }
                    hitNode->markDirty();
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                    update();
                    emit statusMessageChanged(QString("Added %1 batch files").arg(files.size()));
                }
                return true;
            } else if (localX >= 321 && localX <= 406) {
                hitNode->clearBatchFiles();
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged("Cleared batch files");
                return true;
            }
        } else {
            // Row 2: Navigation & Individual Grid
            if (localX >= 16 && localX <= 40) {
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
            } else if (localX >= 102 && localX <= 126) {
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
            } else if (localX >= 135 && localX <= 265) {
                hitNode->setIndividualGridSettings(!hitNode->isIndividualGridSettings());
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged(hitNode->isIndividualGridSettings() ? "Individual grid enabled"
                                                                              : "Individual grid disabled");
                return true;
            } else if (localX >= 276 && localX <= 386) {
                hitNode->applyCurrentGridToAll();
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged("Applied current grid settings to all batch images");
                return true;
            } else if (localX >= 392 && localX <= 472) {
                hitNode->resetGridForCurrent();
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged("Reset grid for current image");
                return true;
            }
        }
    }

    // 3. Bottom Slices Drawer Clicks
    bool drawerExpanded = hitNode->isSlicesDrawerExpanded();
    float drawerH = drawerExpanded ? 136.0f : 28.0f;
    float drawerY = nh - drawerH - 8.0f;

    if (localY >= drawerY) {
        float assetNameX = 10 + contentW - 180.0f;
        if (localY <= drawerY + 20.0f && localX >= assetNameX + 75.0f && localX <= assetNameX + 180.0f) {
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

        if (drawerExpanded) {
            float btnRowY = drawerY + 22.0f;
            // [✓] Include original checkbox
            if (localY >= btnRowY && localY <= btnRowY + 22.0f && localX >= 10 && localX <= 150) {
                hitNode->setIncludeOriginal(!hitNode->isIncludeOriginal());
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }

            // [ ⬇ Скачать все (ZIP) ]
            if (localY >= btnRowY && localY <= btnRowY + 22.0f && localX >= 165 && localX <= 295) {
                std::string imgP = hitNode->getImagePathA();
                if (!imgP.empty() && QFile::exists(QString::fromStdString(imgP))) {
                    QString defZip = QString("assets_%1.zip").arg(hitNode->getId());
                    QString zipDest = Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Zip, defZip);
                    if (!zipDest.isEmpty()) {
                        const auto prepared = Services::ImageInputService::prepare(
                            *hitNode, QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
                                          "/input-assets");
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

            // [ 📋 Отправить в заметку ]
            if (localY >= btnRowY && localY <= btnRowY + 22.0f && localX >= 302 && localX <= 442) {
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
                            int sx = std::clamp(static_cast<int>(normR.x() * srcImg.width()), 0,
                                                srcImg.width() - 1);
                            int sy = std::clamp(static_cast<int>(normR.y() * srcImg.height()), 0,
                                                srcImg.height() - 1);
                            int sw = std::clamp(static_cast<int>(normR.width() * srcImg.width()), 1,
                                                srcImg.width() - sx);
                            int sh = std::clamp(static_cast<int>(normR.height() * srcImg.height()), 1,
                                                srcImg.height() - sy);
                            QImage sub = srcImg.copy(sx, sy, sw, sh);
                            QString sPath =
                                tmpDir + QString("/slice_%1_%2.png").arg(hitNode->getId()).arg(i + 1);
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
                    emit statusMessageChanged(QString("Created Note node with %1 grid slice references")
                                                  .arg(noteState.references.size()));
                }
                return true;
            }

            // Check click/drag on Thumbnail Cards
            float stripY = drawerY + 46.0f;
            if (localY >= stripY + 6.0f && localY <= stripY + 74.0f) {
                float cardX = 16.0f;
                float cardW = 56.0f;
                auto slices = hitNode->computeGridSliceRects();
                for (size_t i = 0; i < slices.size(); ++i) {
                    if (localX >= cardX && localX <= cardX + cardW) {
                        std::string imgP = hitNode->getImagePathA();
                        if (!imgP.empty() && QFile::exists(QString::fromStdString(imgP))) {
                            QImage srcImg(QString::fromStdString(imgP));
                            QRectF normR = slices[i].first;
                            int sx = std::clamp(static_cast<int>(normR.x() * srcImg.width()), 0,
                                                srcImg.width() - 1);
                            int sy = std::clamp(static_cast<int>(normR.y() * srcImg.height()), 0,
                                                srcImg.height() - 1);
                            int sw = std::clamp(static_cast<int>(normR.width() * srcImg.width()), 1,
                                                srcImg.width() - sx);
                            int sh = std::clamp(static_cast<int>(normR.height() * srcImg.height()), 1,
                                                srcImg.height() - sy);
                            QImage sub = srcImg.copy(sx, sy, sw, sh);

                            QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
                            QString tmpSlice =
                                tmpDir + QString("/slice_%1_%2.png").arg(hitNode->getId()).arg(i + 1);
                            sub.save(tmpSlice, "PNG");

                            m_dragImageStartPos = event->pos();
                            m_dragImageCandidateNodeId = hitNode->getId();
                            hitNode->setImagePathB(tmpSlice.toStdString());
                        }
                        return true;
                    }
                    cardX += cardW + 8.0f;
                }
            }
        }
    }

    // 4. Central Image Box & Interactive Live Crop Dragging
    float imageBoxY = ctrlY + (ctrlH > 0 ? (ctrlH + 6.0f) : 0.0f);
    float imageBoxH = std::max(60.0f, drawerY - imageBoxY - 8.0f);
    QRectF dropZone(10, imageBoxY, contentW, imageBoxH);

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
