#include "CanvasWidgetSupport.h"
#include "ImageInputLayout.h"

namespace UI {

bool CanvasWidget::handleImageInputPreviewPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode,
                                                float localX, float localY, QMouseEvent *event,
                                                const Canvas::Point2D &worldPos) {
    Canvas::ImageInputLayout layout(*hitNode);
    const int curMode = hitNode->getImageInputMode(), rows = hitNode->getGridRows(),
              cols = hitNode->getGridCols();
    const QPointF pt(localX, localY);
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
            QString selFile = QFileDialog::getOpenFileName(
                this, "Select Image",
                Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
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
