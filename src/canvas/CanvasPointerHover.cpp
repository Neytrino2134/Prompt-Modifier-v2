#include "TextInputLayout.h"
#include "PromptProcessorLayout.h"
#include "ThreeDGeneratorLayout.h"
#include "services/TripoClient.h"
#include "services/TripoModels.h"
#include "services/ThreeDNodeRequest.h"
namespace {
bool threeDKeyMissing(const Canvas::NodeEntity &node) {
    return !Services::ThreeDNode::provider(node).hasCredentials();
}
} // namespace
#include "TextFieldScroll.h"
#include "MediaViewerLayout.h"
#include "app/Localization.h"
#include "NoteLayout.h"
#include "ImageEditorLayout.h"
#include "ImageOutputLayout.h"
#include "ImageInputLayout.h"
#include "ImageViewerLayout.h"
#include "ImageInputPreviewGeometry.h"
#include "DataReaderLayout.h"
#include "IconConverterLayout.h"
#include <QImageReader>
#include "CanvasWidgetSupport.h"
#include "rendering/NodeAppearance.h"

namespace UI {

void CanvasWidget::updatePointerHover(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    const auto globalAnchor = [this](float worldX, float worldY) {
        const auto screen =
            m_camera.worldToScreen(worldX, worldY, static_cast<float>(width()), static_cast<float>(height()));
        return mapToGlobal(QPoint(qRound(screen.x), qRound(screen.y)));
    };
    // The main window's resize band does not apply to a detached node's own window.
    const bool inNodeWindow = m_hostScopeId && hostWindowFor(m_hostScopeId);
    if (window() && !inNodeWindow && !window()->isMaximized() && !window()->isFullScreen()) {
        QPoint winLocal = window()->mapFromGlobal(event->globalPosition().toPoint());
        const int border = 10;
        if (winLocal.x() <= border || winLocal.x() >= window()->width() - border || winLocal.y() <= border ||
            winLocal.y() >= window()->height() - border) {
            m_lastMousePos = event->pos();
            return;
        }
    }

    // Dynamic Hover Cursor and Socket Highlights when no buttons are pressed
    auto nearby = queryWithGhosts(Canvas::Rect{worldPos.x - 40.0f, worldPos.y - 40.0f, 80.0f, 80.0f});

    // 1. Check Ports
    Canvas::EntityId hitPortNodeId = 0;
    std::string hitPortId = "";
    for (const auto &ent : nearby) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node) {
            const auto *hp = node->hitTestPort(worldPos.x, worldPos.y, 14.0f);
            if (hp) {
                hitPortNodeId = node->getId();
                hitPortId = hp->id;
                break;
            }
        }
    }

    if (hitPortNodeId != 0) {
        m_hoveredNodeId = hitPortNodeId;
        m_hoveredPortId = hitPortId;
        setCursor(Qt::CrossCursor); // "+" cursor on socket hover

        auto targetNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(hitPortNodeId));
        if (targetNode) {
            const auto *p = targetNode->findPort(hitPortId);
            if (p) {
                QString typeStr = p->dataType == Canvas::PortDataType::Svg ? "SVG vector" : p->dataType == Canvas::PortDataType::Any ? "Any data"
                                  : (p->dataType == Canvas::PortDataType::Image ||
                                     p->dataType == Canvas::PortDataType::Control)
                                      ? "Image"
                                      : "Text";
                QString dirStr =
                    (p->direction == Canvas::PortDirection::Output) ? "Output Port" : "Input Port";
                QString hintStr = (p->direction == Canvas::PortDirection::Output)
                                      ? "Drag to Connect"
                                      : (p->isConnected ? "Drag to Disconnect" : "Accepts " + typeStr);
                StyledTooltip::showTooltip(
                    QString("%1: %2 (%3)").arg(dirStr, QString::fromStdString(p->name), typeStr),
                    globalAnchor(targetNode->getPortWorldPosition(hitPortId).x,
                                 targetNode->getPortWorldPosition(hitPortId).y),
                    TooltipPlacement::Top, hintStr);
            }
        }

        m_lastMousePos = event->pos();
        return;
    } else {
        m_hoveredNodeId = 0;
        m_hoveredPortId = "";
    }

    // 2. Check Resize Grip at Bottom-Right Corner
    Canvas::EntityId hitResizeId = 0;
    for (const auto &ent : nearby) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node && !node->isCollapsed() && !node->isHosted() && node->getKind() != Canvas::NodeKind::RerouteDot) {
            float rx = node->getBounds().x + node->getBounds().width;
            float ry = node->getBounds().y + node->getBounds().height;
            if (worldPos.x >= rx - 18.0f && worldPos.x <= rx + 4.0f && worldPos.y >= ry - 18.0f &&
                worldPos.y <= ry + 4.0f) {
                hitResizeId = node->getId();
                break;
            }
        }
    }

    if (m_hoveredResizeNodeId != hitResizeId) {
        if (m_hoveredResizeNodeId != 0) {
            auto prevNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredResizeNodeId));
            if (prevNode) {
                prevNode->setResizeGripHovered(false);
            }
        }
        m_hoveredResizeNodeId = hitResizeId;
        if (m_hoveredResizeNodeId != 0) {
            auto currNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredResizeNodeId));
            if (currNode) {
                currNode->setResizeGripHovered(true);
            }
        }
        requestFrame();
    }

    if (hitResizeId != 0) {
        StyledTooltip::showTooltip("Resize Node", event->globalPosition().toPoint(),
                                   TooltipPlacement::AboveCursor, "Drag Corner");
        setCursor(Qt::SizeFDiagCursor); // Resize diagonal cursor
        m_lastMousePos = event->pos();
        return;
    }

    if (const int handle = imageResizeHandleAt(worldPos)) {
        setCursor(imageResizeCursor(handle));
        m_lastMousePos = event->pos();
        return;
    }
    // Plain images: the body is a move handle.
    if (const auto body = m_scene.hitTest(worldPos.x, worldPos.y); body && (body->getType() == Canvas::EntityType::Image || body->getType() == Canvas::EntityType::Rectangle)) {
        setCursor(Qt::SizeAllCursor);
        m_lastMousePos = event->pos();
        return;
    }

    // 3. Check Entity Hover & Header Button Hover
    Canvas::EntityId hitHeaderNodeId = 0;
    int hitHeaderBtn = -1;

    auto hitEntity = m_scene.hitTest(worldPos.x, worldPos.y);
    const auto hoverId = hitEntity ? hitEntity->getId() : 0;
    const auto previousHover = property("appearanceHoverNode").toULongLong();
    if (previousHover != hoverId) {
        if (auto previous = m_scene.getEntity(previousHover)) {
            previous->setHovered(false);
            if (auto previousNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(previous))
            {
                previousNode->setHoveredEditorControl(-1);
                previousNode->setProperty("input_area_hover","0");
                previousNode->setProperty("image_close_hover","-1");
            }
        }
        setProperty("appearanceHoverNode", QVariant::fromValue(qulonglong(hoverId)));
        if (hitEntity) {
            hitEntity->setHovered(Rendering::NodeAppearance::glowEnabled);
            if (auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
                node && Rendering::NodeAppearance::hoverBringToFront)
                m_scene.bringToFront(hoverId);
        }
        requestFrame();
    } else if (hitEntity)
        hitEntity->setHovered(Rendering::NodeAppearance::glowEnabled);
    if (hitEntity) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
        if (node) {
            float localX = worldPos.x - node->getBounds().x;
            if(node->getKind()==Canvas::NodeKind::ImageInput||node->getKind()==Canvas::NodeKind::ImageEditor){
                const QPointF p(localX,worldPos.y-node->getBounds().y);
                bool inside=false;
                int close=-1;
                if(node->getKind()==Canvas::NodeKind::ImageInput){
                    const Canvas::ImageInputLayout l(*node);
                    inside=l.sourceCount-l.sourceOffset>=0&&l.sourceCount-l.sourceOffset<l.drawnSources()&&l.addTile().contains(p)&&l.gridViewport(false).contains(p);
                    for(int i=0;i<l.drawnSources()&&l.sourceOffset+i<l.sourceCount;++i)
                        if(l.sourceClose(i).contains(p)&&l.gridViewport(false).contains(p))close=l.sourceOffset+i;
                }else{
                    const Canvas::ImageEditorLayout l(*node);
                    const int index=Canvas::EditorCanvasPaging::inputCell(*node,p);
                    inside=index>=0&&index==Canvas::EditorCanvasPaging::inputCount(*node);
                    for(int i=0;i<l.galleryCapacity(false);++i)
                        if(l.inputClose(i).contains(p))close=Canvas::EditorCanvasPaging::index(*node,false,i);
                }
                const auto closeValue=std::to_string(close);
                if(node->getProperty("image_close_hover","-1")!=closeValue){node->setProperty("image_close_hover",closeValue);requestFrame();}
                if(node->getProperty("input_area_hover","0")!=(inside?"1":"0")){node->setProperty("input_area_hover",inside?"1":"0");requestFrame();}
            }
            float localY = worldPos.y - node->getBounds().y;
            float nw = node->getBounds().width;
            float hdrH = node->getHeaderHeight();

            if(node->getKind()==Canvas::NodeKind::Note) {
                const int control=(node->isCollapsed()||Canvas::NodePresentation::simple())?-1:Canvas::NoteLayout(*node).hit({localX,localY});
                if(node->getHoveredEditorControl()!=control){node->setHoveredEditorControl(control);requestFrame();}
            }
            if (node->getKind() == Canvas::NodeKind::PromptProcessor) {
                const int control = (node->isCollapsed() || Canvas::NodePresentation::simple())
                                        ? -1
                                        : Canvas::PromptProcessorLayout(*node).hit(QPointF(localX, localY));
                if (node->getHoveredEditorControl() != control) {
                    node->setHoveredEditorControl(control);
                    requestFrame();
                }
            }
            if (node->getKind() == Canvas::NodeKind::ThreeDGenerator) {
                const int control = (node->isCollapsed() || Canvas::NodePresentation::simple())
                                        ? -1
                                        : Canvas::ThreeDGeneratorLayout(*node, threeDKeyMissing(*node)).hit(QPointF(localX, localY));
                if (node->getHoveredEditorControl() != control) {
                    node->setHoveredEditorControl(control);
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                    requestFrame();
                }
            }
            if (node->getKind() == Canvas::NodeKind::TextInput) {
                const int control =
                    (node->isCollapsed() || Canvas::NodePresentation::simple()) ? -1 : Canvas::TextInputLayout(*node).hit(QPointF(localX, localY));
                if (node->getHoveredEditorControl() != control) {
                    node->setHoveredEditorControl(control);
                    requestFrame();
                }
            }
            if (node->getKind() == Canvas::NodeKind::ImageEditor) {
                int control = (node->isCollapsed() || Canvas::NodePresentation::simple())
                                        ? -1
                                        : Canvas::ImageEditorLayout(*node).hoverAt(QPointF(localX, localY),
                                                                                   node->isSequenceMode());
                // Empty cells of the input / output windows are not interactive: no hover, no tooltip.
                if(control>=1000&&control<1064) {
                    if(Canvas::EditorCanvasPaging::index(*node,false,control-1000)>Canvas::EditorCanvasPaging::inputCount(*node))control=-1;
                } else if(control>=2000&&control<2064) {
                    const int frame=Canvas::EditorCanvasPaging::index(*node,true,control-2000);
                    if(node->isSequenceMode()?frame>=Canvas::EditorCanvasPaging::outputCount(*node):Canvas::ImageEditorLayout::resultPath(*node).empty())control=-1;
                }
                const Canvas::NodeHeaderLayout header(node->getBounds().width, node->headerHostControls());
                if(!node->isHeaderHidden()&&header.hasStatusPills())for(int i=0;i<3;++i)if(header.statusPill(i).contains(localX,localY))control=70+i;
                if (node->getHoveredEditorControl() != control) {
                    node->setHoveredEditorControl(control);
                    requestFrame();
                }
            } else if (node->getKind() == Canvas::NodeKind::ImageOutput) {
                const int control = (node->isCollapsed() || Canvas::NodePresentation::simple())
                                        ? -1
                                        : Canvas::ImageOutputLayout(*node).controlAt(QPointF(localX, localY));
                if (node->getHoveredEditorControl() != control) {
                    node->setHoveredEditorControl(control);
                    requestFrame();
                }
            } else if (node->getKind() == Canvas::NodeKind::ImageViewer) {
                const Canvas::ImageViewerLayout layout(*node);
                const int control=node->isCollapsed()?-1:layout.vector.contains(localX,localY)?9105:layout.ocr.contains(localX,localY)?9104:layout.copy.contains(localX,localY)?9101:layout.toggle.contains(localX,localY)?9102:layout.image.contains(localX,localY)?9103:-1;
                if(node->getHoveredEditorControl()!=control){
                    node->setHoveredEditorControl(control);requestFrame();
                    if(control==9105){const auto b=node->getBounds();
                        StyledTooltip::showTooltip(I18n::text("Copy vector (paste into Photoshop as a shape)"),globalAnchor(b.x+float(layout.vector.center().x()),b.y+float(layout.vector.top())),TooltipPlacement::Top);}
                }
            } else if (node->getKind() == Canvas::NodeKind::ImageInput) {
                int control = (node->isCollapsed() || Canvas::NodePresentation::simple())
                                        ? -1
                                        : Canvas::ImageInputLayout(*node).controlAt(
                                              QPointF(localX, localY), node->getImageInputMode());
                if(control<0 && !node->isCollapsed() && !Canvas::NodePresentation::simple()) {
                    QImageReader reader(QString::fromStdString(node->getImagePathA()));
                    const int tool=Canvas::ImageInputPreviewGeometry(*node,reader.size()).frameToolAt({localX,localY});
                    if(tool>=0)control=300+tool;
                }
                if (node->getHoveredEditorControl() != control) {
                    node->setHoveredEditorControl(control);
                    requestFrame();
                }
            }

            if (node->getKind() == Canvas::NodeKind::IconConverter) {
                const int control = node->isCollapsed() ? -1 : Canvas::IconConverterLayout(*node).hoverAt(localX, localY);
                if (node->getHoveredEditorControl() != control) {
                    node->setHoveredEditorControl(control);
                    requestFrame();
                }
            }

            if (node->getKind() == Canvas::NodeKind::GeminiChat) { // AI Chat buttons: hover state and pointing hand
                int control = -1;
                if (!node->isCollapsed() && !Canvas::NodePresentation::simple())
                    control = Canvas::ChatLayout(*node).hit(QPointF(localX, localY), int(Core::Chat::ChatPersona::getAvailablePersonas().size()),
                                                            !Core::Chat::cachedState(*node).state.messages.empty());
                if (node->getHoveredEditorControl() != control) {
                    node->setHoveredEditorControl(control);
                    requestFrame();
                }
            }
            if (node->getKind() == Canvas::NodeKind::DataReader) {
                const int control =
                    (node->isCollapsed() || Canvas::NodePresentation::simple()) ? -1 : Canvas::DataReaderLayout(*node).hit({localX, localY});
                if (node->getHoveredEditorControl() != control) {
                    node->setHoveredEditorControl(control);
                    requestFrame();
                }
            }
            const bool isReroute = node->getKind() == Canvas::NodeKind::RerouteDot;
            if (!Canvas::NodePresentation::simple() && !isReroute && node->isHeaderHidden() &&
                Canvas::NodeHeaderLayout::restoreButton(nw).contains(localX, localY)) {
                hitHeaderNodeId = node->getId();
                hitHeaderBtn = 12;
                setCursor(Qt::PointingHandCursor);
            }
            if (isReroute) {
                setCursor(Qt::OpenHandCursor);
            } else if (!node->isHeaderHidden() && localY <= hdrH) {
                const Canvas::NodeHeaderLayout headerLayout(nw, node->headerHostControls());
                int button = headerLayout.hit(localX, localY);
                if (button < 0)
                    button = headerLayout.hitWindowButton(localX, localY);
                if (button >= 0) {
                    hitHeaderNodeId = node->getId();
                    hitHeaderBtn = button;
                    setCursor(Qt::PointingHandCursor);
                } else if (node->getKind() == Canvas::NodeKind::ImageEditor &&
                           headerLayout.hasStatusPills() &&
                           (headerLayout.statusPill(0).contains(localX, localY) ||
                            headerLayout.statusPill(2).contains(localX, localY)))
                    setCursor(Qt::PointingHandCursor);
                else if (node->getKind() == Canvas::NodeKind::GeminiChat && node->getHoveredEditorControl() >= 10 &&
                         node->getHoveredEditorControl() <= 11) // Flash / Pro switch in the header
                    setCursor(Qt::PointingHandCursor);
                else
                    setCursor(Qt::SizeAllCursor);
            } else if (node->isHeaderHidden() && localY <= hdrH && hitHeaderBtn != 12) {
                setCursor(Qt::SizeAllCursor);
            } else if (Canvas::NodePresentation::simple()) {
                setCursor(Canvas::NodeLayout::hitTestTextField(*node,{localX,localY})?Qt::IBeamCursor:Qt::ArrowCursor);
            } else if (hitHeaderBtn != 12) {
                // Body: Buttons / Links vs Text input
            if (node->getKind() == Canvas::NodeKind::TextInput) {
                    const Canvas::TextInputLayout layout(*node);
                    setCursor(layout.hit(QPointF(localX, localY)) >= 0           ? Qt::PointingHandCursor
                              : layout.field().contains(QPointF(localX, localY)) ? Qt::IBeamCursor
                                                                                 : Qt::ArrowCursor);
                } else if (node->getKind() == Canvas::NodeKind::ThreeDGenerator) {
                    const QPointF local(localX, localY);
                    setCursor(Canvas::ThreeDGeneratorLayout(*node, threeDKeyMissing(*node)).hit(local) >= 0 ? Qt::PointingHandCursor
                              : Canvas::NodeLayout::hitTestTextField(*node, local)                        ? Qt::IBeamCursor
                                                                                                          : Qt::ArrowCursor);
                } else if (node->getKind() == Canvas::NodeKind::PromptProcessor) {
                    const QPointF local(localX, localY);
                    setCursor(Canvas::PromptProcessorLayout(*node).hit(local) >= 0  ? Qt::PointingHandCursor
                              : Canvas::NodeLayout::hitTestTextField(*node, local) ? Qt::IBeamCursor
                                                                                   : Qt::ArrowCursor);
                } else if (node->getKind() == Canvas::NodeKind::ImageEditor) {
                    const Canvas::ImageEditorLayout layout(*node);const QPointF local(localX,localY);
                    setCursor(layout.prompt().contains(local)?Qt::IBeamCursor:layout.hoverAt(local,node->isSequenceMode())==98?Qt::SizeVerCursor:layout.hoverAt(local,node->isSequenceMode())>=0?Qt::PointingHandCursor:Qt::ArrowCursor);
                } else if (node->getKind() == Canvas::NodeKind::ImageOutput) {
                    const std::string path = !node->getOutputImagePath().empty() ? node->getOutputImagePath()
                                                                                 : node->getImagePathA();
                    const bool hasImage =
                        !node->isGenerating() && !path.empty() && QFile::exists(QString::fromStdString(path));
                    setCursor(Canvas::ImageOutputLayout(*node).cursorAt(QPointF(localX, localY), hasImage));
                } else if(node->getKind()==Canvas::NodeKind::MediaViewer){setCursor(Canvas::MediaViewerLayout(*node).hit({localX,localY})>=0?Qt::PointingHandCursor:Qt::ArrowCursor);} else if(node->getKind()==Canvas::NodeKind::Note) {
                    const int c=Canvas::NoteLayout(*node).hit({localX,localY});
                    setCursor(c>=1000&&(c-1000)%10==4?Qt::IBeamCursor:c>=0?Qt::PointingHandCursor:Canvas::NodeLayout::hitTestTextField(*node,{localX,localY})?Qt::IBeamCursor:Qt::ArrowCursor);
                } else if (node->getKind() == Canvas::NodeKind::DataReader) {
                    setCursor(Canvas::DataReaderLayout(*node).cursor({localX, localY}));
                } else if (node->getKind() == Canvas::NodeKind::GeminiChat) {
                    const Canvas::ChatLayout chat(*node);
                    const QPointF local(localX, localY);
                    setCursor(node->getHoveredEditorControl() >= 0   ? Qt::PointingHandCursor
                              : chat.composer().contains(local)       ? Qt::IBeamCursor
                                                                      : Qt::ArrowCursor);
                } else if (node->getKind() == Canvas::NodeKind::ImageInput) {
                    // Its preview geometry owns the cursor below; do not assign transient shapes.
                } else if (node->getKind() == Canvas::NodeKind::ImageViewer) {
                    setCursor(Canvas::NodeLayout::hitTestTextField(*node,{localX,localY})?Qt::IBeamCursor:Qt::PointingHandCursor);
                } else if (node->getKind() == Canvas::NodeKind::IconConverter) {
                    const Canvas::IconConverterLayout layout(*node);
                    const bool control = layout.cellAt(localX, localY) >= 0 || layout.plusButton.contains(localX, localY) ||
                                         layout.minusButton.contains(localX, localY) || layout.convertButton.contains(localX, localY) ||
                                         layout.reset.contains(localX, localY) || layout.saveIco.contains(localX, localY) ||
                                         layout.savePng.contains(localX, localY) || layout.smoothMenu.contains(localX, localY) ||
                                         layout.smoothSlider.contains(localX, localY);
                    setCursor(control ? Qt::PointingHandCursor : layout.nameField.contains(localX, localY) ? Qt::IBeamCursor : Qt::ArrowCursor);
                } else {
                    setCursor(Qt::IBeamCursor);
                }
            }
        }
    }

    // 3.5 Check Image Area & Floating Action Pill Hover
    Canvas::EntityId hitImageNodeId = 0;
    int hitImageBtn = -1;
    QPoint imageButtonAnchor;

    if (hitEntity) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
        if (node && !node->isCollapsed() && !Canvas::NodePresentation::simple()) {
            float localX = worldPos.x - node->getBounds().x;
            float localY = worldPos.y - node->getBounds().y;
            float nw = node->getBounds().width;
            float nh = node->getBounds().height;
            float hdrH = node->getHeaderHeight();

            if (node->getKind() == Canvas::NodeKind::ImageInput) {
                if (Canvas::ImageInputLayout(*node).previewActionsHovered({localX, localY}))
                    hitImageNodeId = node->getId();
            } else if (localY > hdrH) {
                std::string imgPath =
                    !node->getOutputImagePath().empty() ? node->getOutputImagePath() : node->getImagePathA();
                if(node->getKind()==Canvas::NodeKind::ImageEditor)imgPath=Canvas::ImageEditorLayout::resultPath(*node);
                if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
                    QRectF imgBox;
                    if (node->getKind() == Canvas::NodeKind::ImageViewer) {
                        imgBox = Canvas::ImageViewerLayout(*node).image;
                    } else if (node->getKind() == Canvas::NodeKind::ImageOutput) {
                        imgBox = Canvas::ImageOutputLayout(*node).imageRect();
                    } else if (node->getKind() == Canvas::NodeKind::ImageEditor && !node->isSequenceMode() && !node->isGenerating()) {
                        imgBox = Canvas::ImageEditorLayout(*node).outputCard(0);
                    }

                    if (imgBox.isValid() && imgBox.contains(localX, localY)) {
                        hitImageNodeId = node->getId();
                        const bool withDetach = node->getKind() == Canvas::NodeKind::ImageViewer;
                        const int pillButtons = withDetach ? 5 : 3;
                        float pillW = 76.0f + (pillButtons - 3) * 23.0f;
                        float pillH = 26.0f;
                        float pillX = imgBox.right() - pillW - 6.0f;
                        float pillY = imgBox.top() + 6.0f;
                        QRectF pillRect(pillX, pillY, pillW, pillH);

                        if (pillRect.contains(localX, localY) &&
                            (node->getKind() != Canvas::NodeKind::ImageOutput ||
                             (!node->isGenerating() &&
                              Canvas::ImageOutputLayout(*node).actionAt(QPointF(localX, localY)) >= 0))) {
                            int bIdx = static_cast<int>((localX - (pillX + 4.0f)) / 23.0f);
                            hitImageBtn = std::clamp(bIdx, 0, pillButtons - 1);
                            imageButtonAnchor =
                                globalAnchor(node->getBounds().x + pillX + 4.0f + hitImageBtn * 23.0f + 11.5f,
                                             node->getBounds().y + pillY);
                            setCursor(Qt::PointingHandCursor);
                        } else {
                            if (node->getKind() != Canvas::NodeKind::ImageOutput)
                                setCursor(Qt::OpenHandCursor);
                        }
                    }
                }
            }
        }
    }

    // Update Hovered Image Action Bar across nodes
    if (m_hoveredImageNodeId != hitImageNodeId || m_hoveredImageActionBtn != hitImageBtn) {
        if (m_hoveredImageNodeId != 0) {
            auto prevNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredImageNodeId));
            if (prevNode) {
                prevNode->setImageAreaHovered(false);
                prevNode->setHoveredImageActionBtn(-1);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(prevNode->getId());
            }
        }
        m_hoveredImageNodeId = hitImageNodeId;
        m_hoveredImageActionBtn = hitImageBtn;
        if (m_hoveredImageNodeId != 0) {
            auto currNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredImageNodeId));
            if (currNode) {
                currNode->setImageAreaHovered(true);
                currNode->setHoveredImageActionBtn(hitImageBtn);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(currNode->getId());
            }
        }
        requestFrame();
    }

    // Update Hovered Header Button state across nodes & show StyledTooltip
    if (m_hoveredHeaderNodeId != hitHeaderNodeId || m_hoveredHeaderButton != hitHeaderBtn) {
        if (m_hoveredHeaderNodeId != 0) {
            auto prevNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredHeaderNodeId));
            if (prevNode) {
                prevNode->setHoveredHeaderButton(-1);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(prevNode->getId());
            }
        }
        m_hoveredHeaderNodeId = hitHeaderNodeId;
        m_hoveredHeaderButton = hitHeaderBtn;
        if (m_hoveredHeaderNodeId != 0) {
            auto currNode =
                std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(m_hoveredHeaderNodeId));
            if (currNode) {
                currNode->setHoveredHeaderButton(hitHeaderBtn);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(currNode->getId());
            }
        }
        requestFrame();
    }

    if(auto media=std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);media&&!media->isCollapsed()&&!Canvas::NodePresentation::simple()&&hitHeaderBtn<0&&hitResizeId==0&&hitPortNodeId==0&&(media->getKind()==Canvas::NodeKind::MediaViewer||(media->getKind()==Canvas::NodeKind::DataReader&&Canvas::DataReaderLayout(*media).showMedia))) {
        const auto bounds=media->getBounds();const Canvas::MediaViewerLayout layout(*media);const QPointF point(worldPos.x-bounds.x,worldPos.y-bounds.y);const int c=layout.hit(point);
        const auto value=std::to_string(c);if(media->getProperty("media_hover","-1")!=value){media->setProperty("media_hover",value);m_imageRenderer->getNodeUiRenderer().invalidateNode(media->getId());requestFrame();}
        setCursor(c>=0?Qt::PointingHandCursor:Qt::ArrowCursor);
        if(c>=0){const QStringList tips={"Add media files","Clear local playlist","Play / Pause","Previous media","Next media","Stop","Mute / Unmute","Loop playback","Send all files / current file","Fullscreen","Video files","Audio files","Remove current file"};const QString caption=c<tips.size()?tips[c]:c==20?"Seek":c==21?"Volume":"Select media";const auto r=c<13?layout.button(c):c==20?layout.seek():c==21?layout.volume():layout.item(c-100);StyledTooltip::showTooltip(I18n::text(caption),globalAnchor(bounds.x+float(r.center().x()),bounds.y+float(r.top())),TooltipPlacement::Top);}else StyledTooltip::hideCanvasTooltip();
        m_lastMousePos=event->pos();return;
    }
    auto textHover = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
    if (textHover && hitImageBtn < 0 && textHover->getHoveredEditorControl() >= 0 && hitHeaderBtn < 0 && hitResizeId == 0) {
        if(textHover->getKind()==Canvas::NodeKind::Note) {
            const int c=textHover->getHoveredEditorControl();
            const QStringList names={"Note","References","Prompt Library","Decrease font size","Increase font size","Bold","Italic","Align left","Align center","Align right","Text color","Export ZIP","Add images","Previous page","Next page"};
            QString caption=c<names.size()?names[c]:c==17?QString("Detach text to canvas (no node)"):QString();
            if(c>=1000){int a=(c-1000)%10;caption=a==0?"Open original / Drag to reorder or export":a==1?"Remove image":a==2?"Copy image":a==3?"Image order":"Caption";}
            // Anchored above the control, not the cursor, so it stays put while the mouse moves.
            const Canvas::NoteLayout noteLayout(*textHover);
            QRectF rect=c==0||c==1?noteLayout.tab(c):c==17?noteLayout.detach():c==2?noteLayout.library():c>=3&&c<=10?noteLayout.format(c-3):c>=11&&c<=16?noteLayout.action(c):QRectF();
            if(c>=1000){const int index=(c-1000)/10,a=(c-1000)%10;rect=a==1?noteLayout.remove(index):a==2?noteLayout.copy(index):a==3?noteLayout.order(index):a==4?noteLayout.caption(index):noteLayout.card(index);}
            const auto bounds=textHover->getBounds();
            if(!caption.isEmpty())StyledTooltip::showTooltip(caption,rect.isNull()?QPoint(QCursor::pos()):globalAnchor(bounds.x+float(rect.center().x()),bounds.y+float(rect.top())),TooltipPlacement::AboveCursor);
        } else if (textHover->getKind() == Canvas::NodeKind::ThreeDGenerator) {
            using L = Canvas::ThreeDGeneratorLayout;
            const int control = textHover->getHoveredEditorControl();
            const L layout(*textHover, threeDKeyMissing(*textHover));
            QString title, description;
            switch (control) {
            case L::ProviderTripo: title = "Tripo"; description = L::text("Tripo API: image or multiview to 3D.", "Tripo API: изображение или мультивью в 3D."); break;
            case L::ProviderHy3d: title = "Tencent Hy3D 3.6"; description = L::text("Through Tencent TokenHub: one image or a text prompt. About 70 credits ($1.40) per textured model.", "Через Tencent TokenHub: одно изображение или текст. Около 70 кредитов ($1.40) за модель с текстурой."); break;
            case L::OptBake: title = L::text("Bake lighting into the texture", "Запечь освещение в текстуру"); break;
            case L::OptStyle: title = L::text("Style (text input only)", "Стиль (только для текста)"); break;
            case L::TabMultiview:
                if (layout.hy3d) { title = L::text("Text to 3D", "Текст в 3D"); description = L::text("The prompt below is sent to Hy3D; no image.", "В Hy3D отправляется промпт ниже, без изображения."); break; }
                title = L::text("Multiview to 3D", "Мультивью в 3D"); description = L::text("Front view is required; left, back and right are optional.", "Нужен вид спереди; слева, сзади и справа — по желанию."); break;
            case L::TabImage: title = L::text("Image to 3D", "Изображение в 3D"); description = L::text("One source image.", "Одно исходное изображение."); break;
            case L::KeyBanner: title = L::text("Open API keys", "Открыть ключи API"); break;
            case L::ViewInputs: title = L::text("Input images", "Входные изображения"); break;
            case L::ViewRender: title = L::text("Turntable render from Tripo", "Рендер модели от Tripo"); break;
            case L::Upload: title = L::text("Upload image file", "Загрузить файл изображения"); break;
            case L::Paste: title = L::text("Paste image from clipboard", "Вставить изображение из буфера"); break;
            case L::ClearAll: title = L::text("Clear all images", "Очистить все изображения"); break;
            case L::Slot0: case L::Slot1: case L::Slot2: case L::Slot3: title = L::text("Choose image", "Выбрать изображение"); break;
            case L::SlotClear0: case L::SlotClear1: case L::SlotClear2: case L::SlotClear3: title = L::text("Remove image", "Убрать изображение"); break;
            case L::ModelPrev: title = L::text("Previous model", "Предыдущая модель"); break;
            case L::ModelNext: title = L::text("Next model", "Следующая модель"); break;
            case L::ModelName:
                if (layout.hy3d) { title = L::text("Hy3D model", "Модель Hy3D"); description = Services::ThreeDNode::model(*textHover); break; }
                title = L::text("Tripo model", "Модель Tripo");
                description = QString::fromStdString(textHover->getProperty("threed_model_version", Services::Tripo::kDefaultModel)) + "\n" +
                              L::text("H3.5 is a preview id; it is not in Tripo's public model table yet.", "H3.5 — превью-идентификатор, в публичной таблице моделей Tripo его пока нет.");
                break;
            case L::FaceLimit:
                title = L::text("Face limit", "Лимит полигонов");
                description = layout.hy3d ? L::text("1K to 2M faces. Strict mode forces the exact count.", "От 1K до 2M полигонов. Strict задаёт точное число.")
                                          : L::text("Auto lets Tripo decide. The list stops at the model's ceiling.", "«Авто» — решает Tripo. Список ограничен максимумом модели.");
                break;
            case L::Quality0: case L::Quality1: case L::Quality2: title = layout.hy3d ? L::text("Texture resolution", "Разрешение текстур") : L::text("Texture quality", "Качество текстур"); break;
            case L::OptTexture: title = L::text("Generate textures", "Генерировать текстуры"); break;
            case L::OptPbr: title = L::text("PBR materials (roughness, metallic)", "PBR-материалы (шероховатость, металличность)"); break;
            case L::OptQuad: title = layout.hy3d ? L::text("Fewer texture seams (less detail)", "Меньше швов текстуры (меньше детализации)")
                                                 : L::text("Quad topology; Tripo returns FBX", "Четырёхугольная сетка; Tripo вернёт FBX"); break;
            case L::OptAutoSave: title = layout.hy3d ? L::text("Hy3D results are always saved: TokenHub does not say how long its links live", "Результаты Hy3D сохраняются всегда: срок жизни ссылок TokenHub не указан")
                                                     : L::text("Save the .GLB to the 3D Models folder when done", "Сохранять .GLB в папку 3D Models по готовности"); break;
            case L::Balance: title = L::text("Refresh Tripo credit balance", "Обновить баланс кредитов Tripo"); break;
            case L::LoadTask: title = L::text("Load a task by ID", "Загрузить задачу по ID"); description = L::text("Reads an existing task; spends no credits.", "Читает существующую задачу; кредиты не тратит."); break;
            case L::CopyTask: title = L::text("Copy task ID", "Копировать ID задачи"); break;
            case L::DismissError: title = L::text("Dismiss", "Скрыть"); break;
            case L::Generate: title = layout.busy ? L::text("Stop watching the task", "Остановить отслеживание") : L::text("Generate 3D model", "Сгенерировать 3D-модель");
                if (layout.hy3d)
                    description = layout.busy ? L::text("TokenHub has no cancel: the task keeps running and its credits are charged.", "У TokenHub нет отмены: задача продолжится, кредиты спишутся.")
                                              : L::text("Spends TokenHub credits: ", "Тратит кредиты TokenHub: ") + Services::ThreeDNode::priceEstimate(*textHover);
                else
                    description = layout.busy ? L::text("Tripo has no cancel call; the task may still finish and use credits.", "У Tripo нет отмены: задача может завершиться и списать кредиты.")
                                              : L::text("Spends Tripo credits.", "Тратит кредиты Tripo.");
                break;
            case L::SaveGlb: title = L::text("Save .GLB as...", "Сохранить .GLB как..."); break;
            case L::OpenViewer: title = L::text("Open 3D viewer", "Открыть 3D-просмотр"); break;
            default: break;
            }
            if (!title.isEmpty()) {
                const auto rect = layout.rect(control);
                const auto bounds = textHover->getBounds();
                StyledTooltip::showTooltip(title, globalAnchor(bounds.x + float(rect.center().x()), bounds.y + float(rect.top())),
                                           TooltipPlacement::Top, "", description);
            }
        } else if (textHover->getKind() == Canvas::NodeKind::PromptProcessor) {
            using L = Canvas::PromptProcessorLayout;
            const int control = textHover->getHoveredEditorControl();
            const L layout(*textHover);
            QString title, description;
            switch (control) {
            case L::RandomWord: title = L::text("Add Random Word", "Добавить случайное слово"); break;
            case L::PasteInput: case L::PastePrompt: title = L::text("Paste", "Вставить"); break;
            case L::CopyOutput: case L::CopyPrompt: case L::CopyResult: title = L::text("Copy", "Копировать"); break;
            case L::SaveOutput: case L::SaveResult: title = L::text("Save to library", "Сохранить в библиотеку"); break;
            case L::ImagePaste: title = L::text("Paste image from clipboard", "Вставить изображение из буфера"); break;
            case L::ImageUpload: title = L::text("Upload image file", "Загрузить файл изображения"); break;
            case L::ImageClear: title = L::text("Clear image", "Очистить изображение"); break;
            case L::ImageCopy: title = L::text("Copy image to clipboard", "Копировать изображение"); break;
            case L::ResetPrompt: title = L::text("Reset to default architect prompt", "Сбросить промпт архитектора"); break;
            case L::SafePrompt:
                title = L::text("Safe for commercial use", "Безопасно для коммерческого использования");
                description = L::text("Rewrites the prompt to comply with safety guidelines and avoid policy violations.", "Переписывает промпт для соблюдения правил безопасности.");
                break;
            case L::TechnicalPrompt:
                title = L::text("Technical Prompt", "Технический промпт");
                description = L::text("Converts the prompt into a highly detailed technical specification (lighting, camera, render settings).", "Преобразует промпт в детальное техническое описание (свет, камера, рендер).");
                break;
            case L::ModelFlash: title = "Flash (" + Services::Models::textDefault(false) + ")"; break;
            case L::ModelPro: title = "Pro (" + Services::Models::textDefault(true) + ")"; break;
            case L::Enhance:
                title = layout.multiview ? L::text("Generate Multiview Prompt", "Сгенерировать мультивью промпт") : L::text("Process Prompt", "Обработать промпт");
                description = layout.multiview ? L::text("Analyze image and generate 4-view turnaround prompt", "Анализирует изображение и генерирует промпт для 4 ракурсов")
                                               : L::text("Uses AI to expand and enrich the prompt with descriptive details.", "Использует ИИ для улучшения и обогащения промпта деталями.");
                break;
            case L::Chain:
                title = L::text("Run chain", "Запустить цепочку");
                description = L::text("Executes this node and triggers all connected downstream nodes.", "Выполняет этот узел и запускает все подключенные узлы.");
                break;
            default: break;
            }
            if (!title.isEmpty()) {
                const auto rect = layout.rect(control);
                const auto bounds = textHover->getBounds();
                StyledTooltip::showTooltip(title, globalAnchor(bounds.x + float(rect.center().x()), bounds.y + float(rect.top())),
                                           TooltipPlacement::Top, "", description);
            }
        } else if (textHover->getKind() == Canvas::NodeKind::TextInput) {
            const int control = textHover->getHoveredEditorControl();
            const Canvas::TextInputLayout layout(*textHover);
            const auto rect = (control == 0)   ? layout.library()
                              : (control == 4) ? layout.libraryWindow()
                              : (control == 5) ? layout.clearText()
                              : (control == 6) ? layout.detach()
                                               : layout.action(control - 1);
            const auto bounds = textHover->getBounds();
            const char *captions[] = {"Prompt Library (Меню каталога)", "Добавить в библиотеку",
                                      "Добавить творческую подсказку", "Диктовка",
                                      "Открыть окно библиотеки промптов", "Очистить текст поля",
                                      "Открепить текст на холст (без ноды)"};
            const char *caption = (control >= 0 && control < 7) ? captions[control] : "Prompt Library";
            StyledTooltip::showTooltip(
                QString::fromUtf8(caption),
                globalAnchor(bounds.x + float(rect.center().x()), bounds.y + float(rect.top())),
                TooltipPlacement::AboveCursor);
        } else if (textHover->getKind() == Canvas::NodeKind::ImageOutput) {
            const int control=textHover->getHoveredEditorControl();
            if(control>=30 && control<=33) {
                const char* captions[]={"Очистить текст", "Копировать текст", "Открепить и вставить текст и изображения", "Prompt Library"};
                const auto rect=Canvas::ImageOutputLayout(*textHover).control(control);const auto bounds=textHover->getBounds();
                StyledTooltip::showTooltip(QString::fromUtf8(captions[control-30]),
                    globalAnchor(bounds.x+float(rect.center().x()),bounds.y+float(rect.top())),TooltipPlacement::AboveCursor);
            }
        } else if (textHover->getKind() == Canvas::NodeKind::ImageEditor) {
            const int control = textHover->getHoveredEditorControl();
            if (control >= 50 && control <= 55) {
                const Canvas::ImageEditorLayout layout(*textHover);
                const auto rect = (control == 50)   ? layout.promptLibrary()
                                  : (control == 51) ? layout.promptLibraryWindow()
                                  : (control == 55) ? layout.promptClearText()
                                                    : layout.promptAction(control - 52);
                const auto bounds = textHover->getBounds();
                const char *captions[] = {"Prompt Library (Меню каталога)",
                                          "Открыть окно библиотеки промптов", "Добавить в библиотеку",
                                          "Добавить творческую подсказку", "Диктовка", "Очистить текст поля"};
                StyledTooltip::showTooltip(
                    QString::fromUtf8(captions[control - 50]),
                    globalAnchor(bounds.x + float(rect.center().x()), bounds.y + float(rect.top())),
                    TooltipPlacement::AboveCursor);
            } else {
                QString caption;
                if(control>=0&&control<=7){const QStringList labels={"Select model","Aspect ratio","Resolution","Auto download","Editor settings","Provider","Generate selected frames","Clear outputs"};caption=labels[control];}
                if(control==3)caption=UI::I18n::Controller::instance().language()=="RU"?QString::fromUtf8("Автосохранение\nСохранять сгенерированные изображения в папку изображений"):QString("Auto Download\nSave generated images to the images folder");
                else if(control>=10&&control<14)caption="Aspect ratio: "+Canvas::ImageEditorLayout::quickRatios[control-10];
                else if(control>=20&&control<24)caption="Resolution: "+Canvas::ImageEditorLayout::quickResolutions[control-20];
                else if(control>=30&&control<=34){const QStringList labels={"Batch API Mode","Sequence Mode","Combine frames","Sequential prompts","Edit with prompts"};caption=labels[control-30];}
                else if(control>=40&&control<=47){const QStringList labels={"Select all","Deselect all","Invert selection","Generate selected frames","Download selected","Export ZIP","Send to Note","Refresh connected inputs"};caption=labels[control-40];}
                else if(control>=60&&control<=69){const QStringList labels={"Add input images","Editor settings","Clear input images","Input A","Input B","Scroll output images","Clear outputs","Range start","Range end","Apply range"};caption=labels[control-60];}
                else if(control>=70&&control<=72){const QStringList labels={"Auto-insert into node","Generation status","Download images"};caption=labels[control-70];}
                else if(control>=80&&control<=85){const QStringList labels={"Select all","Deselect all","Invert selection"};caption=labels[(control-80)%3];}
                else if(control==86||control==87)caption=control==86?"Scroll input images":"Scroll output images";
                else if(control==88)caption="Detach and embed images";
                  else if(control==89)caption="Paste image into current Input A / B";
                else if(control>=94&&control<=97){
                    const bool ru=UI::I18n::Controller::instance().language()=="RU";
                    caption=ru?QString::fromUtf8(control%2?"Увеличить миниатюры":"Уменьшить миниатюры"):QString(control%2?"Increase thumbnail size":"Decrease thumbnail size");
                }
                else if(control>=110&&control<=119){const char* labels[]={"Выделить все","Снять выделение","Инвертировать выделение","Скачать выделенные","Скачать выделенные архивом","Отправить выделенные в заметку","Отправить выделенные в Image Input","Очистить историю","Уменьшить эскизы","Увеличить эскизы"};caption=QString::fromUtf8(labels[control-110]);}
                else if(control==121)caption=QString::fromUtf8("Перенести выделенные на холст без ноды");
                else if(control==120)caption=QString::fromUtf8(textHover->getProperty("editor_history_hidden","0")=="1"?"Развернуть историю":"Скрыть историю");
                else if(control>=3000){const char* labels[]={"Удалить из истории","Копировать","Вложить в Image Input",""};caption=QString::fromUtf8(labels[(control-3000)%4]);}
                if(control==32||control==33) {
                    const bool ru=UI::I18n::Controller::instance().language()=="RU";
                    if(control==32)caption=ru?QString::fromUtf8("Объединить кадры\nК каждому выбранному кадру входа A добавляются все изображения входа B как общие референсы. Каждый кадр обрабатывается отдельно; это не склейка изображений в один файл."):QString("Combine frames\nAdd all Input B images as shared references to each selected Input A frame. Frames are processed separately; images are not stitched into one file.");
                    else caption=ru?QString::fromUtf8("Последовательные промпты\nДля каждого выбранного кадра используется его индивидуальный промпт из подключённых данных или настроек кадра. Если его нет, используется общий промпт ноды. Подключённый текст добавляется к промпту каждого кадра."):QString("Sequential prompts\nUse the individual prompt from connected data or frame settings for each selected frame. If absent, use the node's shared prompt. Connected text is added to every frame prompt.");
                    if(!textHover->isSequenceMode())caption+=ru?QString::fromUtf8("\nВключите режим последовательности, чтобы изменить эту опцию."):QString("\nEnable Sequence Mode to change this option.");
                }
                if(!caption.isEmpty()) {
                    const Canvas::ImageEditorLayout layout(*textHover);const auto bounds=textHover->getBounds();
                    const auto rect=control>=70&&control<=72?Canvas::NodeHeaderLayout(bounds.width, textHover->headerHostControls()).statusPill(control-70):layout.hoverRect(control);
                    if(!rect.isEmpty())StyledTooltip::showTooltip(caption,globalAnchor(bounds.x+float(rect.center().x()),bounds.y+float(rect.top())),TooltipPlacement::Top);
                }
            }
        } else if (textHover->getKind() == Canvas::NodeKind::GeminiChat) {
            using L = Canvas::ChatLayout;
            const int control = textHover->getHoveredEditorControl();
            const L chat(*textHover);
            QRectF rect;
            QString tip;
            if (control == L::Flash || control == L::Pro) {
                const bool pro = control == L::Pro;
                rect = chat.modelButton(pro);
                tip = QString(pro ? "Pro: " : "Flash: ") + Services::Models::textSelected(pro) + "\n" + I18n::text("Change the model in Settings → Models");
            } else if (control == L::Paste) { rect = chat.composerButton(0); tip = I18n::text("Paste text or image from the clipboard");
            } else if (control == L::Attach) { rect = chat.composerButton(1); tip = I18n::text("Attach image");
            } else if (control == L::Search) { rect = chat.composerButton(2); tip = I18n::text("Web search");
            } else if (control == L::Send) { rect = chat.composerButton(3); tip = I18n::text("Send message");
            } else if (control == L::Clear) { rect = chat.clearButton(); tip = I18n::text("Clear conversation");
            } else if (control == L::ModesToggle) {
                rect = chat.modesToggle();
                tip = I18n::text(chat.modesCollapsed ? "Show mode icons" : "Hide mode icons");
            } else if (control >= L::PersonaBase) {
                const auto& personas = Core::Chat::ChatPersona::getAvailablePersonas();
                const int index = control - L::PersonaBase;
                if (index < int(personas.size())) {
                    rect = chat.personaItem(index, int(personas.size()));
                    tip = QString::fromStdString(personas[index].description);
                }
            }
            if (!rect.isEmpty() && !tip.isEmpty()) {
                const auto b = textHover->getBounds();
                StyledTooltip::showTooltip(tip, globalAnchor(b.x + float(rect.center().x()), b.y + float(rect.top())), TooltipPlacement::Top);
            }
        } else if (textHover->getKind() == Canvas::NodeKind::ImageInput) {
            const int control = textHover->getHoveredEditorControl();
            if(control==Canvas::ImageInputLayout::PreviewPrevious||control==Canvas::ImageInputLayout::PreviewNext){
                const bool next=control==Canvas::ImageInputLayout::PreviewNext;
                const auto rect=Canvas::ImageInputLayout(*textHover).previewArrow(next);const auto bounds=textHover->getBounds();
                const bool ru=UI::I18n::Controller::instance().language()=="RU";
                StyledTooltip::showTooltip(ru?(next?"Следующее изображение (→)":"Предыдущее изображение (←)"):(next?"Next image (→)":"Previous image (←)"),
                    globalAnchor(bounds.x+float(rect.center().x()),bounds.y+float(rect.top())),TooltipPlacement::Top);
            }
            if(control>=Canvas::ImageInputLayout::InputPreviewMinus&&control<=Canvas::ImageInputLayout::OutputPreviewPlus){
                const bool output=control>=Canvas::ImageInputLayout::OutputPreviewMinus,plus=(control-Canvas::ImageInputLayout::InputPreviewMinus)%2;
                const auto rect=Canvas::ImageInputLayout(*textHover).previewSizeButton(output,plus);const auto b=textHover->getBounds();
                const bool ru=UI::I18n::Controller::instance().language()=="RU";
                const QString tip=ru?QString::fromUtf8(plus?"Увеличить миниатюры":"Уменьшить миниатюры"):QString(plus?"Increase thumbnail size":"Decrease thumbnail size");
                StyledTooltip::showTooltip(tip,globalAnchor(b.x+float(rect.center().x()),b.y+float(rect.top())),TooltipPlacement::Top);
            }
            if(const auto order=Canvas::ImageInputLayout::sourceActionOrder;std::find(order.begin(),order.end(),control)!=order.end()){
                const QStringList tips={"Detach and embed images","Add images","Copy selected image","Paste images","Clear manually added images","Remove selected local image"};
                const int i=int(std::find(order.begin(),order.end(),control)-order.begin());
                const auto rect=Canvas::ImageInputLayout(*textHover).sourceAction(i);const auto b=textHover->getBounds();
                StyledTooltip::showTooltip(I18n::text(tips[i]),globalAnchor(b.x+float(rect.center().x()),b.y+float(rect.top())),TooltipPlacement::Top);
            }
            if (control == Canvas::ImageInputLayout::PreviewCopy) {
                const auto rect = Canvas::ImageInputLayout(*textHover).previewActionButton(control);
                const auto bounds = textHover->getBounds();
                StyledTooltip::showTooltip(I18n::text("Copy Image"),
                    globalAnchor(bounds.x + float(rect.center().x()), bounds.y + float(rect.top())), TooltipPlacement::Top);
            }
            if(control==Canvas::ImageInputLayout::RotateLeft||control==Canvas::ImageInputLayout::RotateRight) {
                const Canvas::ImageInputLayout layout(*textHover);const bool right=control==Canvas::ImageInputLayout::RotateRight;
                const auto rect=layout.previewActionButton(control);const auto bounds=textHover->getBounds();
                StyledTooltip::showTooltip(right?"Повернуть на +90°":"Повернуть на −90°",
                    globalAnchor(bounds.x+float(rect.center().x()),bounds.y+float(rect.top())),TooltipPlacement::Top);
            }
            if(control==Canvas::ImageInputLayout::FullscreenToggle) {
                const Canvas::ImageInputLayout layout(*textHover);const auto rect=layout.previewActionButton(control);const auto bounds=textHover->getBounds();
                StyledTooltip::showTooltip(I18n::text(layout.fullscreen?"Exit fullscreen editing":"Fullscreen editing"),
                    globalAnchor(bounds.x+float(rect.center().x()),bounds.y+float(rect.top())),TooltipPlacement::Top,"",
                    I18n::text("Tabs on top, Input on the left, Output on the right, settings in a floating panel."));
            }
            if(control>=Canvas::ImageInputLayout::ResultActionBase) {
                const int slot=(control-Canvas::ImageInputLayout::ResultActionBase)/3,action=(control-Canvas::ImageInputLayout::ResultActionBase)%3;
                const auto rect=Canvas::ImageInputLayout(*textHover).resultAction(slot,action);const auto bounds=textHover->getBounds();
                const char* titles[]={"Download Image","Copy Image","Detach Image to Canvas"};
                StyledTooltip::showTooltip(I18n::text(titles[action]),globalAnchor(bounds.x+float(rect.center().x()),bounds.y+float(rect.top())),TooltipPlacement::Top);
            }
            if(control==Canvas::ImageInputLayout::FrameToolRect||control==Canvas::ImageInputLayout::FrameToolPolygon) {
                const bool polygon=control==Canvas::ImageInputLayout::FrameToolPolygon;
                const auto rect=Canvas::ImageInputLayout(*textHover).frameToolButton(polygon?1:0);const auto bounds=textHover->getBounds();
                StyledTooltip::showTooltip(I18n::text(polygon?"N-gon crop":"Frame crop"),
                    globalAnchor(bounds.x+float(rect.center().x()),bounds.y+float(rect.top())),TooltipPlacement::Top,"",
                    I18n::text(polygon?"Click to place points. Space, Enter, the check mark or the first point finishes the N-gon; Esc cancels.":"Drag on the image to draw rectangular frames."));
            }
            if(control>=300 && control<306) {
                const auto frames=textHover->getFrameItems();const int index=textHover->getSelectedFrameIndex();
                if(index>=0 && index<int(frames.size())) {
                    QImageReader reader(QString::fromStdString(textHover->getImagePathA()));
                    const Canvas::ImageInputPreviewGeometry preview(*textHover,reader.size());
                    const int count=frames[index].polygon.empty()?6:2,tool=std::min(control-300,count-1);
                    const auto rect=preview.frameTool(frames[index].rect,tool,count);
                    const auto bounds=textHover->getBounds();
                    const char* captions[]={"Удалить рамку (Delete)","Уменьшить число столбцов","Добавить столбец","Уменьшить число строк","Добавить строку","Копировать обрезанное изображение"};
                    StyledTooltip::showTooltip(QString::fromUtf8(captions[tool==count-1?5:tool]),
                        globalAnchor(bounds.x+float(rect.center().x()),bounds.y+float(rect.top())),TooltipPlacement::Top);
                }
            } else if(control==Canvas::ImageInputLayout::SendToNote||control==Canvas::ImageInputLayout::SendToCanvas) {
                const Canvas::ImageInputLayout lay(*textHover);const bool note=control==Canvas::ImageInputLayout::SendToNote;
                const auto rect=note?lay.btnSendToNote():lay.btnSendToCanvas();const auto bounds=textHover->getBounds();
                StyledTooltip::showTooltip(note?"Отправить в заметку":"Перенести на холст без ноды",
                    globalAnchor(bounds.x+float(rect.center().x()),bounds.y+float(rect.top())),TooltipPlacement::Top);
            } else if(control==Canvas::ImageInputLayout::OpenZipFolder) {
                const auto rect=Canvas::ImageInputLayout(*textHover).btnZipFolder();const auto bounds=textHover->getBounds();
                StyledTooltip::showTooltip("Открыть папку с ZIP-архивом",
                    globalAnchor(bounds.x+float(rect.center().x()),bounds.y+float(rect.top())),TooltipPlacement::Top);
            }
            if (control >= Canvas::ImageInputLayout::TabSingle &&
                control <= Canvas::ImageInputLayout::TabBatch) {
                static const QStringList titles{"Original", "Single Crop", "Multiple Frames", "Multiple Grid",
                                                "Batch"};
                static const QStringList descriptions{
                    "Organize and pass original images without modifying them.",
                    "Crop one image or reuse the selected crop across a collection.",
                    "Draw several frames and produce one output image for every region.",
                    "Split the selected image with an adjustable row and column grid.",
                    "Apply one crop or grid template to an entire image collection."};
                const Canvas::ImageInputLayout layout(*textHover);
                const auto tab = layout.modeTab(control);
                const auto bounds = textHover->getBounds();
                StyledTooltip::showTooltip(
                    titles[control],
                    globalAnchor(bounds.x + float(tab.center().x()), bounds.y + float(tab.top())),
                    TooltipPlacement::Top, "", descriptions[control]);
            }
        }
    } else if (hitImageBtn >= 0) {
        QPoint gp = imageButtonAnchor;
        const auto hoveredNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(hitImageNodeId));
        const bool viewer = hoveredNode && hoveredNode->getKind() == Canvas::NodeKind::ImageViewer;
        // Image Viewer: slot 2 detaches, slot 3 clears.
        switch (viewer && hitImageBtn == 2 ? 3 : viewer && hitImageBtn == 3 ? 4 : viewer && hitImageBtn == 4 ? 2 : hitImageBtn) {
        case 4:
            StyledTooltip::showTooltip("Open in Image Input", gp, TooltipPlacement::AboveCursor, "Click",
                                       "Close this viewer and open the image in an Image Input node");
            break;
        case 3:
            StyledTooltip::showTooltip("Detach Image to Canvas", gp, TooltipPlacement::AboveCursor, "Click",
                                       "Place the image on the canvas without a node");
            break;
        case 0:
            StyledTooltip::showTooltip("Download Image", gp, TooltipPlacement::AboveCursor, "Save",
                                       "Save image to disk");
            break;
        case 1:
            StyledTooltip::showTooltip("Copy Image", gp, TooltipPlacement::AboveCursor, "Ctrl+C",
                                       "Copy image to clipboard");
            break;
        case 2:
            StyledTooltip::showTooltip("Clear Image", gp, TooltipPlacement::AboveCursor, "Delete",
                                       "Remove image from node");
            break;
        }
    } else if (hitHeaderBtn >= 0) {
        const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(hitHeaderNodeId));
        const auto bounds = node->getBounds();
        const Canvas::NodeHeaderLayout header(bounds.width, node->headerHostControls());
        const int windowButtonId = Canvas::NodeHeaderLayout::windowButtonId;
        const auto buttonRect = node->isHeaderHidden() ? Canvas::NodeHeaderLayout::restoreButton(bounds.width)
                                : hitHeaderBtn >= windowButtonId ? header.windowButton(hitHeaderBtn - windowButtonId)
                                                                 : header.button(hitHeaderBtn);
        const QPoint gp =
            globalAnchor(bounds.x + float(buttonRect.center().x()), bounds.y + float(buttonRect.top()));
        int tooltipId = hitHeaderBtn; // dock panel buttons are laid out in dockOrder, described by command
        if (tooltipId >= windowButtonId && !node->isInWindow())
            tooltipId = windowButtonId + node->hostCommand(tooltipId - windowButtonId);
        switch (tooltipId) {
        case Canvas::NodeHeaderLayout::toolsToggleId:
            StyledTooltip::showTooltip(header.toolsHidden ? "More Tools" : "Hide Tools", gp, TooltipPlacement::AboveCursor, "Click",
                                       header.toolsHidden ? "Show copy, paste and duplicate buttons" : "Collapse copy, paste and duplicate buttons");
            break;
        case 12:
            StyledTooltip::showTooltip(node->isHeaderHidden() ? "Show Panel" : "Hide Panel", gp,
                                       TooltipPlacement::AboveCursor, "H", "Toggle node header");
            break;
        case 10:
            StyledTooltip::showTooltip("Collapse / Expand Node", gp, TooltipPlacement::AboveCursor, "Click");
            break;
        case 11:
            if (node->isInWindow())
                StyledTooltip::showTooltip("Pin Window (Always on Top)", gp, TooltipPlacement::AboveCursor, "Click",
                                           "Keep the mini-app window above other windows");
            else
                StyledTooltip::showTooltip("Pin Node (Always on Top)", gp, TooltipPlacement::AboveCursor,
                                           "Click");
            break;
        case 0:
            if (node->isHosted())
                StyledTooltip::showTooltip(node->isInWindow() ? "Close Window" : "Close Panel", gp,
                                           TooltipPlacement::AboveCursor, "Click", "Return to Canvas");
            else
                StyledTooltip::showTooltip("Close Node", gp, TooltipPlacement::AboveCursor, "Delete",
                                           "Remove node from canvas");
            break;
        case Canvas::NodeHeaderLayout::windowButtonId:
            if (node->isInWindow())
                StyledTooltip::showTooltip("Window size: 1024 x 768 / 1920 x 1080 / 960 x 1080", gp,
                                           TooltipPlacement::AboveCursor, "Click");
            else
                StyledTooltip::showTooltip("Move Panel Left", gp, TooltipPlacement::AboveCursor, "Click",
                                           "Step through the quarter columns");
            break;
        case Canvas::NodeHeaderLayout::windowButtonId + 1:
            if (node->isInWindow())
                StyledTooltip::showTooltip("Previous screen half", gp, TooltipPlacement::AboveCursor, "Click");
            else
                StyledTooltip::showTooltip("Move Panel Right", gp, TooltipPlacement::AboveCursor, "Click",
                                           "Step through the quarter columns");
            break;
        case Canvas::NodeHeaderLayout::windowButtonId + 2:
            StyledTooltip::showTooltip(node->isInWindow() ? "Next screen half" : "Pin to Left Half", gp,
                                       TooltipPlacement::AboveCursor, node->isInWindow() ? "Click" : "Ctrl+Left",
                                       node->isInWindow() ? "" : "Dock the node into the left half of the canvas");
            break;
        case Canvas::NodeHeaderLayout::windowButtonId + 3:
            StyledTooltip::showTooltip("Pin to Right Half", gp, TooltipPlacement::AboveCursor, "Ctrl+Right",
                                       "Dock the node into the right half of the canvas");
            break;
        case Canvas::NodeHeaderLayout::windowButtonId + 5:
            StyledTooltip::showTooltip(node->getProperty("dock_focus") == "1" ? "Exit Full Screen Focus" : "Full Screen Focus", gp,
                                       TooltipPlacement::AboveCursor, "Esc",
                                       "Full screen the window, then the node over the header and canvas toolbars");
            break;
        case Canvas::NodeHeaderLayout::windowButtonId + 4:
            StyledTooltip::showTooltip(node->dockSlot() == Canvas::DockSlot::Full ? "Restore Panel" : "Maximize Panel",
                                       gp, TooltipPlacement::AboveCursor, "Click");
            break;
        case 1:
            if (node->isHosted())
                StyledTooltip::showTooltip("Return to Canvas", gp, TooltipPlacement::AboveCursor, "Ctrl+Down",
                                           node->isInWindow() ? "Close the mini-app window and return the node to the canvas"
                                                              : "Return the node to the canvas");
            else
                StyledTooltip::showTooltip("Detach into separate mini-app window", gp, TooltipPlacement::AboveCursor,
                                           "Ctrl+Up", "Open the node in its own window; a ghost keeps its ports");
            break;
        case 2:
            StyledTooltip::showTooltip("Sever All Connections", gp, TooltipPlacement::AboveCursor, "Cut",
                                       "Disconnect all wires");
            break;
        case 3:
            StyledTooltip::showTooltip("Duplicate Node", gp, TooltipPlacement::AboveCursor, "D",
                                       "Create an empty copy of the node");
            break;
        case 4:
            StyledTooltip::showTooltip("Duplicate with Content", gp, TooltipPlacement::AboveCursor, "Ctrl+D",
                                       "Clone node including prompt and outputs");
            break;
        case 5:
            StyledTooltip::showTooltip("Copy Node Content", gp, TooltipPlacement::AboveCursor, "Ctrl+C",
                                       "Copy prompt/image to clipboard");
            break;
        case 6:
            StyledTooltip::showTooltip("Paste Clipboard Content", gp, TooltipPlacement::AboveCursor, "Ctrl+V",
                                       "Paste text/image into node");
            break;
        case 7:
            StyledTooltip::showTooltip("Clear Node Content", gp, TooltipPlacement::AboveCursor, "Trash",
                                       "Reset prompt and generated images");
            break;
        case 8:
            StyledTooltip::showTooltip("Rename Node", gp, TooltipPlacement::AboveCursor, "F2",
                                       "Edit node title");
            break;
        case 9:
            StyledTooltip::showTooltip("Node Help & Presets", gp, TooltipPlacement::AboveCursor, "?",
                                       "Show parameters and guidance");
            break;
        }
    } else if (hitPortNodeId == 0 && hitResizeId == 0) {
        StyledTooltip::hideCanvasTooltip();
    }

    if (hitEntity) {
        const auto textNode=std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
        const bool promptProcessorText=textNode&&textNode->getKind()==Canvas::NodeKind::PromptProcessor&&hitPortNodeId==0&&hitResizeId==0;
        if(textNode&&!textNode->isCollapsed()&&(textNode->getKind()==Canvas::NodeKind::TextInput||textNode->getKind()==Canvas::NodeKind::ImageEditor||promptProcessorText)) {
            const QPointF local(worldPos.x-textNode->getBounds().x,worldPos.y-textNode->getBounds().y);
            if(const auto field=Canvas::NodeLayout::hitTestTextField(*textNode,local);field&&field->multiline) {
                const QRectF track(field->bounds.right()-13,field->innerRect().top(),11,field->innerRect().height());
                // Text that fits has no scrollbar in the Prompt Processor, so the strip stays a text area.
                if(track.contains(local)&&(!promptProcessorText||Canvas::TextFieldScroll::measure(*textNode,*field,m_textController).maximum>0))setCursor(Qt::PointingHandCursor);
            }
        }
        const auto input = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);
        if (!Canvas::NodePresentation::simple() && input && input->getKind() == Canvas::NodeKind::ImageInput && !input->isCollapsed() &&
            hitResizeId == 0 && hitPortNodeId == 0 && hitHeaderBtn < 0 && m_currentTool == CanvasTool::Edit) {
            const QPointF local(worldPos.x - input->getBounds().x, worldPos.y - input->getBounds().y);
            if (local.y() > input->getHeaderHeight()) {
                QImageReader reader(QString::fromStdString(input->getImagePathA()));
                const auto shape = Canvas::ImageInputPreviewGeometry(*input, reader.size()).cursorAt(local);
                if (cursor().shape() != shape)
                    setCursor(shape);
            }
        }
        m_lastMousePos = event->pos();
        return;
    }

    // 4. Default Tool Cursor on Canvas
    if (m_currentTool == CanvasTool::Cutter || m_currentTool == CanvasTool::Selection ||
        m_currentTool == CanvasTool::Arrow || m_currentTool == CanvasTool::Rectangle) {
        setCursor(Qt::CrossCursor);
    } else if (m_currentTool == CanvasTool::Text) {
        setCursor(Qt::IBeamCursor);
    } else if (m_currentTool == CanvasTool::Reroute) {
        // Over a wire the cross shape is swapped for the target cursor by the Rounded Gradient style.
        setCursor(property("rerouteTargetActive").toBool() ? Qt::CrossCursor : Qt::PointingHandCursor);
    } else if (m_currentTool == CanvasTool::DollyZoom || m_isZPressed) {
        setCursor(Qt::SizeHorCursor);
    } else {
        setCursor(Qt::OpenHandCursor); // Empty canvas: grab to pan / right-drag the window.
    }

    m_lastMousePos = event->pos();
}

} // namespace UI


