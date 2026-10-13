#include "CanvasWidgetSupport.h"
#include "ImageInputLayout.h"

namespace UI {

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
        emit statusMessageChanged(hitNode->isIncludeOriginal() ? "Included original image"
                                                               : "Excluded original image");
        return true;
    }

    if (layout.toggleBorderThickness().contains(pt)) {
        const bool enabled = !hitNode->isBorderThicknessEnabled();
        if (enabled) {
            bool ok = false;
            const int width = QInputDialog::getInt(
                this, "Grid gutters", "Gutter width in original-image pixels:",
                QString::fromStdString(hitNode->getImageInputSetting("grid_border_width", "2")).toInt(), 0,
                200, 1, &ok);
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

    // 3. Asset Set Row & Actions
    if (layout.assetNameInputBox().contains(pt)) {
        bool ok = false;
        QString curName = QString::fromStdString(hitNode->getAssetName());
        QString newName = QInputDialog::getText(this, "Asset Name",
                                                "Enter asset name prefix:", QLineEdit::Normal, curName, &ok);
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
            QString zipDest =
                Services::StoragePaths::uniquePath(Services::StoragePaths::Category::Zip, defZip);
            if (!zipDest.isEmpty()) {
                const auto prepared = Services::ImageInputService::prepare(
                    *hitNode,
                    QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/input-assets");
                if (!prepared.error.isEmpty()) {
                    emit statusMessageChanged(prepared.error);
                    return true;
                }
                const auto res = Services::exportFramesZip(prepared.frames, zipDest);
                emit statusMessageChanged(
                    res.error.isEmpty() ? QString("Exported %1 slices to ZIP: %2").arg(res.count).arg(zipDest)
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
                noteId, hitNode->getBounds().x + hitNode->getBounds().width + 40.0f, hitNode->getBounds().y);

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
                    int sy =
                        std::clamp(static_cast<int>(normR.y() * srcImg.height()), 0, srcImg.height() - 1);
                    int sw =
                        std::clamp(static_cast<int>(normR.width() * srcImg.width()), 1, srcImg.width() - sx);
                    int sh = std::clamp(static_cast<int>(normR.height() * srcImg.height()), 1,
                                        srcImg.height() - sy);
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
            emit statusMessageChanged(
                QString("Created Note node with %1 grid slice references").arg(noteState.references.size()));
        }
        return true;
    }

    if (handleImageInputSettingsPress(hitNode, localX, localY, event, worldPos))
        return true;
    if (handleImageInputPreviewPress(hitNode, localX, localY, event, worldPos))
        return true;
    return false;
}

} // namespace UI
