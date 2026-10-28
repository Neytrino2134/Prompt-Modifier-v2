#include "app/ShortcutRegistry.h"
#include "MaskPaintCanvasSupport.h"

namespace UI {

MaskPaintCanvas::TransformHandle MaskPaintCanvas::hitTestHandle(const QPointF &boardPt) const {
    const QRectF imgRect = computeImageBoardRect();
    const double handleSize = 12.0 / m_zoom;

    const auto nearPt = [handleSize](const QPointF &p1, const QPointF &p2) {
        return QLineF(p1, p2).length() <= handleSize;
    };

    if (nearPt(boardPt, imgRect.topLeft()))
        return TransformHandle::TopLeft;
    if (nearPt(boardPt, imgRect.topRight()))
        return TransformHandle::TopRight;
    if (nearPt(boardPt, imgRect.bottomLeft()))
        return TransformHandle::BottomLeft;
    if (nearPt(boardPt, imgRect.bottomRight()))
        return TransformHandle::BottomRight;
    if (imgRect.contains(boardPt))
        return TransformHandle::Body;
    return TransformHandle::None;
}

void MaskPaintCanvas::finishGesture(bool cancel) {
    if (m_isDrawing) {
        if (cancel) {
            applySnapshot(m_gestureBefore);
        } else if (m_tool == Tool::Rectangle) {
            if (!m_maskImage.isNull()) {
                QPainter p(&m_maskImage);
                p.setRenderHint(QPainter::Antialiasing);
                if (m_isEraser)
                    p.setCompositionMode(QPainter::CompositionMode_Clear);
                p.setPen(QPen(QColor(0, 210, 255, int(m_brushOpacity * 255)), m_brushSize));
                p.setBrush(Qt::NoBrush);
                p.drawRect(QRectF(m_startPos, m_lastPos).normalized());
            }
        } else if (m_tool == Tool::ColorRectangle) {
            if (!m_rasterEdits.isNull()) {
                QPainter p(&m_rasterEdits);
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(QPen(m_drawColor, m_brushSize));
                p.setBrush(Qt::NoBrush);
                p.drawRect(QRectF(m_startPos, m_lastPos).normalized());
            }
        }
        if (!cancel) {
            m_redo.clear();
            m_undo.push_back(m_gestureBefore);
            trimHistory();
        }
    } else if (m_isTransforming) {
        if (cancel) {
            applySnapshot(m_gestureBefore);
        } else {
            m_redo.clear();
            m_undo.push_back(m_gestureBefore);
            trimHistory();
        }
    }

    m_isDrawing = false;
    m_isPanning = false;
    m_isTransforming = false;
    m_activeHandle = TransformHandle::None;
    notifyHistory();
    updateCursor();
    update();
}

void MaskPaintCanvas::mousePressEvent(QMouseEvent *event) {
    if (m_sourceImage.isNull())
        return;
    setFocus();

    // Pan with Middle Click, or Left Click in Hand tool / Space held
    if (event->button() == Qt::MiddleButton ||
        (event->button() == Qt::LeftButton && (m_tool == Tool::Hand || m_spaceHeld))) {
        finishGesture();
        m_isPanning = true;
        m_panStart = event->position();
        m_panOrigin = m_viewOffset;
        updateCursor();
        event->accept();
        return;
    }

    if (event->button() != Qt::LeftButton)
        return;

    // Eyedropper tool: sample exact pixel color under cursor
    if (m_tool == Tool::Eyedropper) {
        const QPoint pos = event->position().toPoint();
        const QImage px = grab(QRect(pos, QSize(1, 1))).toImage();
        const QColor picked = px.pixelColor(0, 0);
        if (picked.isValid()) {
            setDrawColor(picked);
            emit colorPicked(picked);
        }
        event->accept();
        return;
    }

    // Zoom tool
    if (m_tool == Tool::Zoom) {
        zoomAt(m_zoom * ((event->modifiers() & Qt::AltModifier) ? 0.8 : 1.25), event->position());
        event->accept();
        return;
    }

    const QPointF boardPt = (event->position() - m_viewOffset) / m_zoom;

    // Transform Tool
    if (m_tool == Tool::Transform) {
        const TransformHandle handle = hitTestHandle(boardPt);
        if (handle != TransformHandle::None) {
            m_gestureBefore = takeSnapshot();
            m_isTransforming = true;
            m_activeHandle = handle;
            m_transformStartMouse = event->position();
            m_transformStartRect = m_imageState;
            m_transformStartAspect =
                (m_imageState.height() > 0.0) ? (m_imageState.width() / m_imageState.height()) : 1.0;
            updateCursor();
            event->accept();
            return;
        }
    }

    // Mask & Raster Drawing Tools
    const QPointF point = imagePosition(event->position());
    if (!QRectF(QPointF{}, m_sourceImage.size()).contains(point))
        return;

    m_gestureBefore = takeSnapshot();
    m_isDrawing = true;
    m_startPos = m_lastPos = point;

    if (m_tool == Tool::Brush) {
        paintBrushStroke(point);
    } else if (m_tool == Tool::Pencil) {
        paintPencilStroke(point);
    }
    event->accept();
}

void MaskPaintCanvas::mouseMoveEvent(QMouseEvent *event) {
    m_hovering = true;
    m_hoverPos = event->position();

    if (m_isPanning) {
        m_viewOffset = m_panOrigin + event->position() - m_panStart;
        update();
        return;
    }

    if (m_isTransforming && (event->buttons() & Qt::LeftButton)) {
        const double dx = (event->position().x() - m_transformStartMouse.x()) / m_zoom;
        const double dy = (event->position().y() - m_transformStartMouse.y()) / m_zoom;

        const double canvHalfW = m_canvasSize.width() / 2.0;
        const double canvHalfH = m_canvasSize.height() / 2.0;
        const double snapDist = m_isSnappingEnabled ? (10.0 / m_zoom) : 0.0;

        if (m_activeHandle == TransformHandle::Body) {
            double newX = m_transformStartRect.x() + dx;
            double newY = m_transformStartRect.y() + dy;
            const double imgHalfW = m_transformStartRect.width() / 2.0;
            const double imgHalfH = m_transformStartRect.height() / 2.0;

            if (m_isSnappingEnabled) {
                // Snap edges and center to canvas boundaries
                const double leftEdge = newX - imgHalfW;
                const double rightEdge = newX + imgHalfW;
                const double topEdge = newY - imgHalfH;
                const double bottomEdge = newY + imgHalfH;

                if (std::abs(leftEdge - (-canvHalfW)) < snapDist)
                    newX = -canvHalfW + imgHalfW;
                else if (std::abs(rightEdge - canvHalfW) < snapDist)
                    newX = canvHalfW - imgHalfW;
                else if (std::abs(leftEdge) < snapDist)
                    newX = imgHalfW;
                else if (std::abs(rightEdge) < snapDist)
                    newX = -imgHalfW;
                else if (std::abs(newX) < snapDist)
                    newX = 0;

                if (std::abs(topEdge - (-canvHalfH)) < snapDist)
                    newY = -canvHalfH + imgHalfH;
                else if (std::abs(bottomEdge - canvHalfH) < snapDist)
                    newY = canvHalfH - imgHalfH;
                else if (std::abs(topEdge) < snapDist)
                    newY = imgHalfH;
                else if (std::abs(bottomEdge) < snapDist)
                    newY = -imgHalfH;
                else if (std::abs(newY) < snapDist)
                    newY = 0;
            }
            m_imageState = QRectF(newX, newY, m_transformStartRect.width(), m_transformStartRect.height());
        } else {
            // Corner Handles Resizing
            const double origHalfW = m_transformStartRect.width() / 2.0;
            const double origHalfH = m_transformStartRect.height() / 2.0;
            double left = m_transformStartRect.x() - origHalfW;
            double right = m_transformStartRect.x() + origHalfW;
            double top = m_transformStartRect.y() - origHalfH;
            double bottom = m_transformStartRect.y() + origHalfH;

            if (m_activeHandle == TransformHandle::TopLeft) {
                left += dx;
                top += dy;
            }
            if (m_activeHandle == TransformHandle::TopRight) {
                right += dx;
                top += dy;
            }
            if (m_activeHandle == TransformHandle::BottomLeft) {
                left += dx;
                bottom += dy;
            }
            if (m_activeHandle == TransformHandle::BottomRight) {
                right += dx;
                bottom += dy;
            }

            if (m_isSnappingEnabled) {
                if (m_activeHandle == TransformHandle::TopLeft ||
                    m_activeHandle == TransformHandle::BottomLeft) {
                    left = snapValue(left, -canvHalfW, snapDist);
                    left = snapValue(left, 0, snapDist);
                }
                if (m_activeHandle == TransformHandle::TopRight ||
                    m_activeHandle == TransformHandle::BottomRight) {
                    right = snapValue(right, canvHalfW, snapDist);
                    right = snapValue(right, 0, snapDist);
                }
                if (m_activeHandle == TransformHandle::TopLeft ||
                    m_activeHandle == TransformHandle::TopRight) {
                    top = snapValue(top, -canvHalfH, snapDist);
                    top = snapValue(top, 0, snapDist);
                }
                if (m_activeHandle == TransformHandle::BottomLeft ||
                    m_activeHandle == TransformHandle::BottomRight) {
                    bottom = snapValue(bottom, canvHalfH, snapDist);
                    bottom = snapValue(bottom, 0, snapDist);
                }
            }

            double newW = std::abs(right - left);
            double newH = std::abs(bottom - top);

            if (!m_isFreeAspect && m_transformStartAspect > 0.0) {
                if (newW / m_transformStartAspect > newH)
                    newH = newW / m_transformStartAspect;
                else
                    newW = newH * m_transformStartAspect;

                if (m_activeHandle == TransformHandle::TopLeft) {
                    left = right - newW;
                    top = bottom - newH;
                }
                if (m_activeHandle == TransformHandle::TopRight) {
                    right = left + newW;
                    top = bottom - newH;
                }
                if (m_activeHandle == TransformHandle::BottomLeft) {
                    left = right - newW;
                    bottom = top + newH;
                }
                if (m_activeHandle == TransformHandle::BottomRight) {
                    right = left + newW;
                    bottom = top + newH;
                }
            }

            m_imageState = QRectF((left + right) / 2.0, (top + bottom) / 2.0, std::max(10.0, newW),
                                  std::max(10.0, newH));
        }
        update();
        return;
    }

    if (!m_isDrawing && m_tool == Tool::Transform) {
        const QPointF boardPt = (event->position() - m_viewOffset) / m_zoom;
        const TransformHandle handle = hitTestHandle(boardPt);
        if (handle != m_activeHandle) {
            m_activeHandle = handle;
            updateCursor();
        }
    }

    if (m_isDrawing && (event->buttons() & Qt::LeftButton)) {
        const QPointF point = imagePosition(event->position());
        if (m_tool == Tool::Brush) {
            paintBrushLine(m_lastPos, point);
        } else if (m_tool == Tool::Pencil) {
            paintPencilLine(m_lastPos, point);
        }
        m_lastPos = point;
    }

    update();
}

void MaskPaintCanvas::mouseReleaseEvent(QMouseEvent *event) {
    if (m_isDrawing && event->button() == Qt::LeftButton) {
        const QPointF point = imagePosition(event->position());
        if (m_tool == Tool::Brush && point != m_lastPos) {
            paintBrushLine(m_lastPos, point);
        } else if (m_tool == Tool::Pencil && point != m_lastPos) {
            paintPencilLine(m_lastPos, point);
        }
        m_lastPos = point;
        finishGesture();
    } else if (m_isTransforming && event->button() == Qt::LeftButton) {
        finishGesture();
    } else if (m_isPanning && (event->button() == Qt::MiddleButton || event->button() == Qt::LeftButton)) {
        m_viewOffset = m_panOrigin + event->position() - m_panStart;
        finishGesture();
    }
}

void MaskPaintCanvas::wheelEvent(QWheelEvent *event) {
    const double delta = event->pixelDelta().isNull() ? event->angleDelta().y() : event->pixelDelta().y();
    zoomAt(m_zoom * std::pow(1.0015, delta), event->position());
    event->accept();
}

void MaskPaintCanvas::keyPressEvent(QKeyEvent *event) {
    auto& registry=UI::ShortcutRegistry::instance();
    registry.add("UI::MaskPaintCanvas.cancel","Маска","Отменить жест",{QKeySequence("Esc")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("Esc")[0].key(),QKeySequence("Esc")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("UI::MaskPaintCanvas.undo","Маска","Отменить",{QKeySequence("Ctrl+Z")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("Ctrl+Z")[0].key(),QKeySequence("Ctrl+Z")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("UI::MaskPaintCanvas.redo","Маска","Повторить",{QKeySequence("Ctrl+Y"),QKeySequence("Ctrl+Shift+Z")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("Ctrl+Y")[0].key(),QKeySequence("Ctrl+Y")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("UI::MaskPaintCanvas.smaller","Маска","Уменьшить кисть",{QKeySequence("[")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("[")[0].key(),QKeySequence("[")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("UI::MaskPaintCanvas.larger","Маска","Увеличить кисть",{QKeySequence("]")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("]")[0].key(),QKeySequence("]")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    registry.add("UI::MaskPaintCanvas.fit","Маска","Вписать",{QKeySequence("F")},this,[this]{setProperty("shortcutBypass",true);QKeyEvent key(QEvent::KeyPress,QKeySequence("F")[0].key(),QKeySequence("F")[0].keyboardModifiers());keyPressEvent(&key);setProperty("shortcutBypass",false);});
    bool blocked=false;const auto input=UI::ShortcutRegistry::normalized(event);const auto translated=property("shortcutBypass").toBool()?input:registry.translate({"Маска"},input,&blocked);if(blocked){event->accept();return;}QKeyEvent mapped(event->type(),translated[0].key(),translated[0].keyboardModifiers());if(translated!=QKeySequence(event->keyCombination()))event=&mapped;

    if (event->key() == Qt::Key_Escape && (m_isDrawing || m_isPanning || m_isTransforming)) {
        finishGesture(true);
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Undo)) {
        undo();
        return;
    }
    if (event->matches(QKeySequence::Redo)) {
        redo();
        return;
    }
    if (event->key() == Qt::Key_Space) {
        if (!event->isAutoRepeat()) {
            finishGesture();
            m_spaceHeld = true;
            updateCursor();
        }
        return;
    }
    if (event->key() == Qt::Key_BracketLeft) {
        setBrushSize(m_brushSize - 5);
        return;
    }
    if (event->key() == Qt::Key_BracketRight) {
        setBrushSize(m_brushSize + 5);
        return;
    }
    if (event->key() == Qt::Key_F) {
        fitView();
        return;
    }
    QWidget::keyPressEvent(event);
}

void MaskPaintCanvas::keyReleaseEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Space) {
        if (!event->isAutoRepeat()) {
            m_spaceHeld = false;
            updateCursor();
        }
        return;
    }
    QWidget::keyReleaseEvent(event);
}

void MaskPaintCanvas::leaveEvent(QEvent *event) {
    m_hovering = false;
    update();
    QWidget::leaveEvent(event);
}

void MaskPaintCanvas::focusOutEvent(QFocusEvent *event) {
    finishGesture();
    m_spaceHeld = false;
    updateCursor();
    QWidget::focusOutEvent(event);
}

} // namespace UI
