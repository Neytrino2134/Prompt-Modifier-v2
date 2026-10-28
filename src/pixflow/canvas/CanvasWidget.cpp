#include "app/ShortcutRegistry.h"
#include "CanvasWidget.h"
#include "../layers/BitmapLayer.h"
#include "../hotkeys/QuickFavoritesPopup.h"
#include <QPaintEvent>
#include <QMimeData>
#include <QUrl>
#include <QFileInfo>
#include <cmath>

namespace QuickCanvas {

CanvasWidget::CanvasWidget(ToolManager* toolManager, QWidget* parent)
    : QWidget(parent), m_toolManager(toolManager) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAcceptDrops(true);
    setAttribute(Qt::WA_OpaquePaintEvent);

    connect(&m_marchingAntsTimer, &QTimer::timeout, this, [this]() {
        if (m_doc && !m_doc->getSelectionMask().isEmpty()) {
            m_marchingAntsPhase = (m_marchingAntsPhase + 1) % 8;
            update();
        }
    });
    m_marchingAntsTimer.setInterval(50);
    m_marchingAntsTimer.setObjectName("PixFlow.selectionAnimation");

    if (m_toolManager) {
        connect(m_toolManager, &ToolManager::activeToolChanged, this, [this]() {
            updateCursor();
            update();
        });
    }
}

void CanvasWidget::setDocument(std::shared_ptr<Document> doc) {
    if (m_doc != doc) {
        if (m_doc) disconnect(m_doc.get(), nullptr, this, nullptr);
        m_doc = doc;
        if (m_doc) {
            connect(m_doc.get(), &Document::contentChanged, this, qOverload<>(&CanvasWidget::update));
            zoomToFit();
        } else {
            update();
        }
    }
}

void CanvasWidget::setZoom(double zoom) {
    double clamped = std::clamp(zoom, 0.05, 32.0);
    if (std::abs(m_zoom - clamped) > 0.0001) {
        m_zoom = clamped;
        if (m_doc) m_doc->setZoom(m_zoom);
        emit zoomChanged(m_zoom);
        update();
    }
}

void CanvasWidget::zoomToFit() {
    if (!m_doc || m_doc->getWidth() <= 0 || m_doc->getHeight() <= 0) return;

    double margin = 40.0;
    double availW = std::max(10.0, width() - margin);
    double availH = std::max(10.0, height() - margin);

    double scaleX = availW / m_doc->getWidth();
    double scaleY = availH / m_doc->getHeight();
    double fitZoom = std::min(scaleX, scaleY);
    if (fitZoom > 1.0) fitZoom = 1.0;

    m_zoom = fitZoom;
    m_panOffset.setX((width() - m_doc->getWidth() * m_zoom) / 2.0);
    m_panOffset.setY((height() - m_doc->getHeight() * m_zoom) / 2.0);

    emit zoomChanged(m_zoom);
    update();
}

void CanvasWidget::zoomToActual() {
    setZoom(1.0);
    if (m_doc) {
        m_panOffset.setX((width() - m_doc->getWidth()) / 2.0);
        m_panOffset.setY((height() - m_doc->getHeight()) / 2.0);
    }
    update();
}

void CanvasWidget::setPanOffset(const QPointF& offset) {
    m_panOffset = offset;
    update();
}

QPointF CanvasWidget::screenToDoc(const QPoint& screenPos) const {
    return QPointF((screenPos.x() - m_panOffset.x()) / m_zoom,
                   (screenPos.y() - m_panOffset.y()) / m_zoom);
}

QPoint CanvasWidget::docToScreen(const QPointF& docPos) const {
    return QPoint(static_cast<int>(docPos.x() * m_zoom + m_panOffset.x()),
                  static_cast<int>(docPos.y() * m_zoom + m_panOffset.y()));
}

void CanvasWidget::updateCursor() {
    if (m_spacePressed || m_isPanning) {
        setCursor(m_isPanning ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
    } else if (m_toolManager && m_toolManager->getActiveTool()) {
        ToolType t = m_toolManager->getActiveTool()->getType();
        if (t == ToolType::Hand) {
            setCursor(m_isPanning ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
        } else if (t == ToolType::Zoom) {
            setCursor(Qt::SizeHorCursor);
        } else {
            setCursor(m_toolManager->getActiveTool()->getCursor());
        }
    } else {
        setCursor(Qt::ArrowCursor);
    }
}

void CanvasWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    const bool animate=isVisible()&&m_doc&&!m_doc->getSelectionMask().isEmpty();
    if(animate&&!m_marchingAntsTimer.isActive())m_marchingAntsTimer.start();
    else if(!animate)m_marchingAntsTimer.stop();
    QPainter painter(this);
    painter.fillRect(rect(), QColor(26, 27, 30)); // Canvas viewport dark gray

    if (!m_doc) {
        painter.setPen(QColor(100, 100, 110));
        painter.drawText(rect(), Qt::AlignCenter, "Нет открытых документов\nНажмите Скриншот или перетащите изображение");
        return;
    }

    painter.save();
    painter.translate(m_panOffset);
    painter.scale(m_zoom, m_zoom);

    // Render document background, layers, and marching ants
    m_renderer.drawDocument(painter, m_doc.get(), m_zoom, m_marchingAntsPhase);

    // Render active tool overlay (transform bounding box, selection rect, etc.)
    if (m_toolManager && m_toolManager->getActiveTool()) {
        m_toolManager->getActiveTool()->drawOverlay(m_doc.get(), painter, m_zoom);
    }

    painter.restore();
}

void CanvasWidget::hideEvent(QHideEvent* event) {
    m_marchingAntsTimer.stop();
    QWidget::hideEvent(event);
}

void CanvasWidget::mousePressEvent(QMouseEvent* event) {
    bool isHandTool = (m_toolManager && m_toolManager->getActiveTool() &&
                       m_toolManager->getActiveTool()->getType() == ToolType::Hand);

    if (m_spacePressed || event->button() == Qt::MiddleButton || (isHandTool && event->button() == Qt::LeftButton)) {
        m_isPanning = true;
        m_lastMousePos = event->pos();
        updateCursor();
        return;
    }

    bool isZoomTool = (m_toolManager && m_toolManager->getActiveTool() &&
                       m_toolManager->getActiveTool()->getType() == ToolType::Zoom);
    if (isZoomTool && (event->button() == Qt::LeftButton || event->button() == Qt::RightButton)) {
        m_isZoomDolly = true;
        m_dollyStartPos = event->pos();
        m_dollyStartZoom = m_zoom;
        m_dollyAnchorDocPos = screenToDoc(event->pos());
        return;
    }

    if (m_doc && m_toolManager && m_toolManager->getActiveTool()) {
        QPointF docPos = screenToDoc(event->pos());
        m_toolManager->getActiveTool()->mousePress(m_doc.get(), docPos, event);
        update();
    }
}

void CanvasWidget::mouseMoveEvent(QMouseEvent* event) {
    QPointF docPos = screenToDoc(event->pos());
    emit mousePositionChanged(docPos.toPoint());

    if (m_isPanning) {
        QPoint delta = event->pos() - m_lastMousePos;
        m_lastMousePos = event->pos();
        m_panOffset += delta;
        update();
        return;
    }

    if (m_isZoomDolly) {
        int deltaX = event->pos().x() - m_dollyStartPos.x();
        // Dolly zoom: horizontal dragging (right = zoom in, left = zoom out)
        double factor = std::pow(1.012, deltaX);
        double newZoom = std::clamp(m_dollyStartZoom * factor, 0.05, 32.0);
        m_zoom = newZoom;
        if (m_doc) m_doc->setZoom(m_zoom);
        m_panOffset = m_dollyStartPos - m_dollyAnchorDocPos * m_zoom;
        emit zoomChanged(m_zoom);
        update();
        return;
    }

    if (m_doc && m_toolManager && m_toolManager->getActiveTool()) {
        m_toolManager->getActiveTool()->mouseMove(m_doc.get(), docPos, event);
        update();
    }
}

void CanvasWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (m_isPanning) {
        m_isPanning = false;
        updateCursor();
        return;
    }

    if (m_isZoomDolly) {
        m_isZoomDolly = false;
        int deltaX = event->pos().x() - m_dollyStartPos.x();
        int deltaY = event->pos().y() - m_dollyStartPos.y();
        if (std::abs(deltaX) < 4 && std::abs(deltaY) < 4) {
            // Click without dragging: zoom step centered on click position
            double factor = (event->button() == Qt::RightButton || (event->modifiers() & Qt::AltModifier)) ? (1.0 / 1.4) : 1.4;
            double newZoom = std::clamp(m_zoom * factor, 0.05, 32.0);
            m_zoom = newZoom;
            if (m_doc) m_doc->setZoom(m_zoom);
            m_panOffset = m_dollyStartPos - m_dollyAnchorDocPos * m_zoom;
            emit zoomChanged(m_zoom);
            update();
        }
        updateCursor();
        return;
    }

    if (m_doc && m_toolManager && m_toolManager->getActiveTool()) {
        QPointF docPos = screenToDoc(event->pos());
        m_toolManager->getActiveTool()->mouseRelease(m_doc.get(), docPos, event);
        update();
    }
}

void CanvasWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    if (m_doc && m_toolManager && m_toolManager->getActiveTool()) {
        QPointF docPos = screenToDoc(event->pos());
        m_toolManager->getActiveTool()->mouseDoubleClick(m_doc.get(), docPos, event);
        update();
    }
}

void CanvasWidget::wheelEvent(QWheelEvent* event) {
    if (event->modifiers() & Qt::ShiftModifier) {
        // Shift + Wheel: horizontal pan
        m_panOffset.setX(m_panOffset.x() + event->angleDelta().y() / 2.0);
        update();
        event->accept();
    } else if (event->modifiers() & Qt::AltModifier) {
        // Alt + Wheel: vertical pan
        m_panOffset.setY(m_panOffset.y() + event->angleDelta().y() / 2.0);
        update();
        event->accept();
    } else {
        // Default Wheel (and Ctrl+Wheel): Smooth Zoom in/out centered on cursor
        double numDegrees = event->angleDelta().y() / 8.0;
        double numSteps = numDegrees / 15.0;
        double factor = std::pow(1.15, numSteps);

        QPoint mousePos = event->position().toPoint();
        QPointF docPosBefore = screenToDoc(mousePos);

        double newZoom = std::clamp(m_zoom * factor, 0.05, 32.0);
        m_zoom = newZoom;
        if (m_doc) m_doc->setZoom(m_zoom);

        m_panOffset = mousePos - docPosBefore * m_zoom;

        emit zoomChanged(m_zoom);
        update();
        event->accept();
    }
}

void CanvasWidget::keyPressEvent(QKeyEvent* event) {
    bool blocked=false;const auto input=UI::ShortcutRegistry::normalized(event);const auto translated=UI::ShortcutRegistry::instance().translate({"PixFlow: Вид"},input,&blocked);if(blocked){event->accept();return;}QKeyEvent mapped(event->type(),translated[0].key(),translated[0].keyboardModifiers());if(translated!=QKeySequence(event->keyCombination()))event=&mapped;

    if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        m_spacePressed = true;
        updateCursor();
    } else if (UI::ShortcutRegistry::instance().matches("app.favorites",event)) {
        UI::ShortcutRegistry::instance().showFavorites(this,QCursor::pos());
        event->accept();
        return;
    } else if (event->key() == Qt::Key_1 && event->modifiers() == Qt::NoModifier) {
        zoomToActual();
    } else if (event->key() == Qt::Key_0 && event->modifiers() == Qt::NoModifier) {
        zoomToFit();
    } else if (m_doc && m_toolManager && m_toolManager->getActiveTool()) {
        m_toolManager->getActiveTool()->keyPress(m_doc.get(), event);
        update();
    }
    QWidget::keyPressEvent(event);
}

void CanvasWidget::keyReleaseEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
        m_spacePressed = false;
        updateCursor();
    } else if (m_doc && m_toolManager && m_toolManager->getActiveTool()) {
        m_toolManager->getActiveTool()->keyRelease(m_doc.get(), event);
        update();
    }
    QWidget::keyReleaseEvent(event);
}

void CanvasWidget::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls() || event->mimeData()->hasImage()) {
        event->acceptProposedAction();
    }
}

void CanvasWidget::dropEvent(QDropEvent* event) {
    if (!m_doc) return;

    if (event->mimeData()->hasImage()) {
        QImage img = qvariant_cast<QImage>(event->mimeData()->imageData());
        if (!img.isNull()) {
            QPoint dropPos = event->position().toPoint();
            auto layer = std::make_shared<BitmapLayer>("Вставленное изображение", img);
            layer->setPosition(screenToDoc(dropPos));
            m_doc->getLayerStack().addLayer(layer);
            m_doc->setModified(true);
            update();
            event->acceptProposedAction();
            return;
        }
    }

    if (event->mimeData()->hasUrls()) {
        for (const auto& url : event->mimeData()->urls()) {
            if (url.isLocalFile()) {
                QImage img(url.toLocalFile());
                if (!img.isNull()) {
                    QFileInfo fi(url.toLocalFile());
                    auto layer = std::make_shared<BitmapLayer>(fi.fileName(), img);
                    layer->setPosition(screenToDoc(event->position().toPoint()));
                    m_doc->getLayerStack().addLayer(layer);
                    m_doc->setModified(true);
                    update();
                }
            }
        }
        event->acceptProposedAction();
    }
}

} // namespace QuickCanvas
