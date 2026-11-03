#include "TextInputLayout.h"
#include "ImageEditorLayout.h"
#include "ImageOutputLayout.h"
#include "ImageInputLayout.h"
#include "CanvasWidgetSupport.h"
#include "rendering/NodeAppearance.h"

namespace UI {

bool CanvasWidget::updateNodeMoveGesture(QMouseEvent *event, const Canvas::Point2D &worldPos) {
    if (m_isDraggingEntities) {
        float rawDx = worldPos.x - m_dragStartWorldPos.x;
        float rawDy = worldPos.y - m_dragStartWorldPos.y;

        float effectiveDx = rawDx;
        float effectiveDy = rawDy;
        m_activeSmartGuides.clear();

        // If dragging single node, calculate smart guides snapping against nearby nodes
        if (m_draggingInitialPositions.size() == 1) {
            auto draggedEnt = m_scene.getEntity(m_draggingInitialPositions[0].id);
            if (draggedEnt) {
                Canvas::Rect targetBounds = draggedEnt->getBounds();
                float curTargetX = m_draggingInitialPositions[0].initialPos.x + rawDx;
                float curTargetY = m_draggingInitialPositions[0].initialPos.y + rawDy;
                float targetW = targetBounds.width;
                float targetH = targetBounds.height;

                float snapThreshold = 10.0f / std::max(0.01f, m_camera.getZoom());
                bool snappedX = false;
                bool snappedY = false;

                if (m_smartGuidesEnabled) {
                    float bestDistX = snapThreshold;
                    float snapDeltaX = 0.0f;
                    Rendering::SmartGuide bestGuideX;

                    float bestDistY = snapThreshold;
                    float snapDeltaY = 0.0f;
                    Rendering::SmartGuide bestGuideY;

                    float myPointsX[3] = {curTargetX, curTargetX + targetW * 0.5f, curTargetX + targetW};
                    float myPointsY[3] = {curTargetY, curTargetY + targetH * 0.5f, curTargetY + targetH};

                    for (const auto &[otherId, otherEnt] : m_scene.getAllEntities()) {
                        if (otherId == draggedEnt->getId() || !otherEnt)
                            continue;
                        const Canvas::Rect &ob = otherEnt->getBounds();

                        float otherPointsX[3] = {ob.x, ob.x + ob.width * 0.5f, ob.x + ob.width};
                        float otherPointsY[3] = {ob.y, ob.y + ob.height * 0.5f, ob.y + ob.height};

                        // Check X alignment
                        for (int i = 0; i < 3; ++i) {
                            for (int j = 0; j < 3; ++j) {
                                float dist = std::abs(myPointsX[i] - otherPointsX[j]);
                                if (dist < bestDistX) {
                                    bestDistX = dist;
                                    snapDeltaX = otherPointsX[j] - myPointsX[i];
                                    snappedX = true;
                                    float guidePos = otherPointsX[j];
                                    float yStart = std::min(curTargetY, ob.y) - 40.0f;
                                    float yEnd = std::max(curTargetY + targetH, ob.y + ob.height) + 40.0f;
                                    bestGuideX = {true, guidePos, yStart, yEnd};
                                }
                            }
                        }

                        // Check Y alignment
                        for (int i = 0; i < 3; ++i) {
                            for (int j = 0; j < 3; ++j) {
                                float dist = std::abs(myPointsY[i] - otherPointsY[j]);
                                if (dist < bestDistY) {
                                    bestDistY = dist;
                                    snapDeltaY = otherPointsY[j] - myPointsY[i];
                                    snappedY = true;
                                    float guidePos = otherPointsY[j];
                                    float xStart = std::min(curTargetX, ob.x) - 40.0f;
                                    float xEnd = std::max(curTargetX + targetW, ob.x + ob.width) + 40.0f;
                                    bestGuideY = {false, guidePos, xStart, xEnd};
                                }
                            }
                        }
                    }

                    if (snappedX) {
                        effectiveDx = rawDx + snapDeltaX;
                        m_activeSmartGuides.push_back(bestGuideX);
                    }
                    if (snappedY) {
                        effectiveDy = rawDy + snapDeltaY;
                        m_activeSmartGuides.push_back(bestGuideY);
                    }
                }

                // Grid snap if not magnetically snapped by smart guides
                if (m_snapToGrid) {
                    if (!snappedX) {
                        float finalX =
                            std::round((m_draggingInitialPositions[0].initialPos.x + effectiveDx) / 20.0f) *
                            20.0f;
                        effectiveDx = finalX - m_draggingInitialPositions[0].initialPos.x;
                    }
                    if (!snappedY) {
                        float finalY =
                            std::round((m_draggingInitialPositions[0].initialPos.y + effectiveDy) / 20.0f) *
                            20.0f;
                        effectiveDy = finalY - m_draggingInitialPositions[0].initialPos.y;
                    }
                }
            }
        } else if (m_snapToGrid && !m_draggingInitialPositions.empty()) {
            // Multi-drag: snap leader entity to 20px grid
            float finalX = std::round((m_draggingInitialPositions[0].initialPos.x + rawDx) / 20.0f) * 20.0f;
            float finalY = std::round((m_draggingInitialPositions[0].initialPos.y + rawDy) / 20.0f) * 20.0f;
            effectiveDx = finalX - m_draggingInitialPositions[0].initialPos.x;
            effectiveDy = finalY - m_draggingInitialPositions[0].initialPos.y;
        }

        for (const auto &item : m_draggingInitialPositions) {
            auto entity = m_scene.getEntity(item.id);
            if (entity) {
                Canvas::Rect b = entity->getBounds();
                b.x = item.initialPos.x + effectiveDx;
                b.y = item.initialPos.y + effectiveDy;
                if (entity->getBounds().x != b.x || entity->getBounds().y != b.y)
                    m_scene.updateEntityBounds(item.id, b);
            }
        }
        updateGroupDropTarget(worldPos);
        return true;
    }

    if (m_isMarqueeSelecting) {
        float startX = m_marqueeStartWorldPos.x;
        float startY = m_marqueeStartWorldPos.y;
        float currX = worldPos.x;
        float currY = worldPos.y;

        m_currentMarqueeWorldRect = Canvas::Rect{std::min(startX, currX), std::min(startY, currY),
                                                 std::abs(currX - startX), std::abs(currY - startY)};

        bool isAdditive = (event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier));
        m_scene.selectInRect(m_currentMarqueeWorldRect, isAdditive);
        return true;
    }

    return false;
}

} // namespace UI
