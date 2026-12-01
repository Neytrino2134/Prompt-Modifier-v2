#include "TextInputLayout.h"
#include "services/PreviewImageCache.h"
#include "ImageEditorLayout.h"
#include "ImageOutputLayout.h"
#include "ImageInputLayout.h"
#include "CanvasWidgetSupport.h"
#include "rendering/NodeAppearance.h"
#include "IconConverterLayout.h"
#include "core/icon/IconConverterState.h"
#include <QStandardPaths>

namespace UI {
namespace {
// A press inside a node's own window runs under that window's camera (HostScope). A drag
// started right there would keep that camera for its whole modal loop, so drops on the main
// canvas or on other nodes landed in the wrong place. Start it once the scope has ended.
void execDrag(QDrag* drag,Qt::DropActions actions,Qt::DropAction defaultAction,bool hostScoped) {
    if(!hostScoped){drag->exec(actions,defaultAction);drag->deleteLater();return;}
    QPointer<QDrag> guard(drag);
    QTimer::singleShot(0,drag->source(),[guard,actions,defaultAction]{if(guard){guard->exec(actions,defaultAction);guard->deleteLater();}});
}
}

bool CanvasWidget::updateMediaDragGesture(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    if(property("noteDragNode").toULongLong()&&(event->buttons()&Qt::LeftButton)) {
        if((event->pos()-property("noteDragStart").toPoint()).manhattanLength()<QApplication::startDragDistance())return true;
        const auto id=property("noteDragNode").toULongLong();const auto ref=property("noteDragReference").toString();
        setProperty("noteDragNode",QVariant());setProperty("noteDragReference",QVariant());
        auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(id));if(!node)return true;
        auto state=Core::Text::NoteNodeState::fromNode(*node);
        for(const auto& item:state.references)if(QString::fromStdString(item.id)==ref) {
            auto* mime=new QMimeData;const auto path=QString::fromStdString(item.image);
            mime->setUrls({QUrl::fromLocalFile(path)});
            mime->setData("application/x-promptmodifier-note-reference",QJsonDocument(QJsonObject{{"document",m_documentId},{"node",QString::number(id)},{"reference",ref}}).toJson(QJsonDocument::Compact));
            auto* drag=new QDrag(this);drag->setMimeData(mime);
            const auto preview=Services::PreviewImageCache::instance().getAsync(path,256);
            if(!preview.isNull())drag->setPixmap(QPixmap::fromImage(preview.scaled(120,120,Qt::KeepAspectRatio,Qt::SmoothTransformation)));
            execDrag(drag,Qt::CopyAction|Qt::MoveAction,Qt::CopyAction,m_hostScopeId!=0);return true;
        }return true;
    }
    if (m_isOrbiting3D && (event->buttons() & Qt::LeftButton)) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_orbitingNodeId));
        if (node) {
            QPoint diff = event->pos() - m_orbitStartMousePos;
            float newYaw = m_orbitInitialYaw - static_cast<float>(diff.x()) * 0.75f;
            float newPitch =
                std::clamp(m_orbitInitialPitch - static_cast<float>(diff.y()) * 0.75f, -85.0f, 85.0f);
            node->setProperty("threed_yaw", std::to_string(newYaw));
            node->setProperty("threed_pitch", std::to_string(newPitch));
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            return true;
        }
    }

    if (m_textController.isActive() && (event->buttons() & Qt::LeftButton)) {
        auto ent = m_scene.getEntity(m_textController.getActiveNodeId());
        if (ent) {
            float localX = worldPos.x - ent->getBounds().x;
            float localY = worldPos.y - ent->getBounds().y;
            if (m_textController.handleMouseMove(QPointF(localX, localY), event->buttons())) {
                m_imageRenderer->getNodeUiRenderer().invalidateNode(ent->getId());
                update();
                m_lastMousePos = event->pos();
                return true;
            }
        }
    }

    if ((event->buttons() & Qt::LeftButton) && m_dragImageCandidateNodeId != 0 && !QApplication::activePopupWidget()) {
        if ((event->pos() - m_dragImageStartPos).manhattanLength() >= QApplication::startDragDistance()) {
            Canvas::EntityId dragNodeId = m_dragImageCandidateNodeId;
            m_dragImageCandidateNodeId = 0;
            m_clickCandidateImageBox = false;
            m_clickCandidateNodeId = 0;
            m_isDraggingEntities = false;
            m_draggingInitialPositions.clear();

            auto candNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(dragNodeId));
            setProperty("iconPressNode", QVariant()); // the press became a drag: the icon editor must not open on release
            if (candNode) {
                std::string imgPath = !candNode->getOutputImagePath().empty() ? candNode->getOutputImagePath()
                                                                              : candNode->getImagePathA();
                if (candNode->getKind()==Canvas::NodeKind::ImageInput) {
                    imgPath=candNode->getProperty("input_drag_path",candNode->getImagePathA());
                    const auto& sources=candNode->getBatchFiles();
                    const auto source=std::find(sources.begin(),sources.end(),imgPath);
                    if(source!=sources.end()||imgPath==candNode->getImagePathA()) {
                        const int index=source==sources.end()?0:int(source-sources.begin());
                        const auto root=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/input-assets";
                        imgPath=Services::ImageInputService::namedFile(*candNode,QString::fromStdString(imgPath),root,index+1).toStdString();
                    }
                }
                if (candNode->getKind() == Canvas::NodeKind::IconConverter) {
                    // The frame under the cursor leaves as a PNG named after the icon and its size.
                    using State = Core::Icon::IconConverterState;
                    const auto sizes = Canvas::IconConverterLayout::displaySizes();
                    const int cell = property("iconPressCell").toInt();
                    imgPath.clear();
                    if (cell >= 0 && cell < int(sizes.size())) {
                        const QImage image = State::resolveCached(*candNode).value(sizes[cell]).image;
                        QString name = State::fileSafeName(State::name(*candNode));
                        if (name.isEmpty()) name = "icon";
                        const QString directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/icon-drags";
                        QDir().mkpath(directory);
                        const QString file = QString("%1/%2_%3.png").arg(directory, name).arg(sizes[cell]);
                        if (!image.isNull() && image.save(file, "PNG"))
                            imgPath = file.toStdString();
                    }
                }
                if (candNode->getKind() == Canvas::NodeKind::ImageEditor) {
                    const auto bank = candNode->getProperty("editor_drag_source", "output");
                    const auto &images = bank == "output" ? candNode->getEditorOutputImages()
                                                          : (bank == "B" ? candNode->getEditorInputImagesB()
                                                                         : candNode->getEditorInputImages());
                    const int index =
                        bank == "output"
                            ? candNode->getEditorSelectedOutputIndex()
                            : (bank == "B" ? QString::fromStdString(
                                                 candNode->getProperty("editor_selected_b_index", "0"))
                                                 .toInt()
                                           : candNode->getSelectedSourceFrameIndex());
                    imgPath = index >= 0 && index < int(images.size()) ? images[index] : "";
                    if (bank == "history")
                        imgPath = candNode->getProperty("editor_drag_history_path", "");
                    else if (imgPath.empty() && index == 0)
                        imgPath = bank == "output"
                                      ? candNode->getOutputImagePath()
                                      : (bank == "B" ? candNode->getImagePathB() : candNode->getImagePathA());
                }
                if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
                    auto *drag = new QDrag(this);
                    auto *mimeData = new QMimeData();

                    QList<QUrl> urls;
                    urls.append(QUrl::fromLocalFile(QString::fromStdString(imgPath)));
                    mimeData->setUrls(urls);
                    mimeData->setText(QString::fromStdString(imgPath));

                    QImage fullImg(QString::fromStdString(imgPath));
                    if (!fullImg.isNull()) {
                        mimeData->setImageData(fullImg);
                        QImage preview =
                            fullImg.scaled(100, 100, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                        drag->setPixmap(QPixmap::fromImage(preview));
                        drag->setHotSpot(QPoint(preview.width() / 2, preview.height() / 2));
                    }

                    drag->setMimeData(mimeData);
                    execDrag(drag, Qt::CopyAction | Qt::MoveAction, Qt::IgnoreAction, m_hostScopeId != 0);
                    return true;
                }
            }
        }
    }

    if (m_isDraggingEntities &&
        (event->pos() - m_clickCandidateMousePos).manhattanLength() >= QApplication::startDragDistance()) {
        m_clickCandidateImageBox = false;
        m_clickCandidateNodeId = 0;
    }

    return false;
}

} // namespace UI
