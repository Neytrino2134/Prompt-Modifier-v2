#include "CanvasWidgetSupport.h"
#include "ImageInputLayout.h"

namespace UI {

bool CanvasWidget::handleImageInputSettingsPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode,
                                                 float localX, float localY, QMouseEvent *event,
                                                 const Canvas::Point2D &worldPos) {
    Canvas::ImageInputLayout layout(*hitNode);
    const int curMode = hitNode->getImageInputMode(), rows = hitNode->getGridRows(),
              cols = hitNode->getGridCols();
    const QPointF pt(localX, localY);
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
        struct Preset {
            int r;
            int c;
        };
        std::vector<Preset> leftPresets = {{1, 1}, {1, 2}, {2, 1}, {2, 2}, {3, 3}, {4, 4}};
        for (int i = 0; i < 6; ++i) {
            if (layout.rowPresetBtn(i).contains(pt)) {
                hitNode->setGridRows(leftPresets[i].r);
                hitNode->setGridCols(leftPresets[i].c);
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                emit statusMessageChanged(
                    QString("Applied %1x%2 grid preset").arg(leftPresets[i].c).arg(leftPresets[i].r));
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
                    emit statusMessageChanged(
                        QString("Applied %1x%2 grid preset").arg(rightPresets[i].c).arg(rightPresets[i].r));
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
        struct CropPreset {
            QString label;
            float w;
        };
        std::vector<CropPreset> cPresets = {{"1:1", 42.0f}, {"16:9", 48.0f}, {"9:16", 48.0f}, {"4:3", 42.0f},
                                            {"3:4", 42.0f}, {"Free", 48.0f}, {"Reset", 52.0f}};
        float cpx = setPanel.left() + 110.0f;
        for (size_t i = 0; i < cPresets.size(); ++i) {
            QRectF cpRect(cpx, setPanel.top() + 6.0f, cPresets[i].w, 26.0f * layout.scale);
            if (cpRect.contains(pt)) {
                if (i == 0)
                    hitNode->setCropBounds(0.1f, 0.1f, 0.8f, 0.8f);
                else if (i == 1)
                    hitNode->setCropBounds(0.05f, 0.2f, 0.9f, 0.506f);
                else if (i == 2)
                    hitNode->setCropBounds(0.2f, 0.05f, 0.506f, 0.9f);
                else if (i == 3)
                    hitNode->setCropBounds(0.05f, 0.15f, 0.9f, 0.675f);
                else if (i == 4)
                    hitNode->setCropBounds(0.15f, 0.05f, 0.675f, 0.9f);
                else if (i == 6)
                    hitNode->setCropBounds(0.0f, 0.0f, 1.0f, 1.0f);
                hitNode->setImageInputMode(1); // switch to crop mode
                hitNode->markDirty();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                update();
                return true;
            }
            cpx += cPresets[i].w + 6.0f;
        }
    }

    return false;
}

} // namespace UI
