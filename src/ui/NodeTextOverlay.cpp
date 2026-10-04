#include "NodeTextOverlay.h"
#include "../canvas/CanvasWidget.h"
#include <QMouseEvent>
#include <QWheelEvent>
#include <QApplication>
#include <QRegion>
#include <cmath>

namespace UI {
NodeTextOverlay::NodeTextOverlay(CanvasWidget* canvas) : QPlainTextEdit(canvas), m_canvas(canvas) {
    setObjectName("inlineNodeTextEditor"); setAttribute(Qt::WA_NativeWindow);
    setAccessibleName("Текст внутри ноды"); setPlaceholderText("Введите текст…");
    setLineWrapMode(QPlainTextEdit::WidgetWidth); setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    viewport()->installEventFilter(this); hide();
}
void NodeTextOverlay::attach(std::shared_ptr<Canvas::NodeEntity> node) {
    if (node != m_node) { m_node = std::move(node); m_forwardingPan = false; }
    syncGeometry();
}
void NodeTextOverlay::syncGeometry() {
    if (!m_node || m_node->isCollapsed() || m_canvas->getScene().getEntity(m_node->getId()) != m_node ||
        m_canvas->getCamera().getZoom() < 0.35f) { hide(); return; }
    const auto b = m_node->getBounds(); const auto zoom = m_canvas->getCamera().getZoom();
    const auto p = m_canvas->getCamera().worldToScreen(b.x+12, b.y+m_node->getHeaderHeight()+12,
        static_cast<float>(m_canvas->width()), static_cast<float>(m_canvas->height()));
    // Match the retained card's current body layout; final toolbar chrome is a separate M2 task.
    const QRect target(qRound(p.x), qRound(p.y), qRound((b.width-24)*zoom), qRound((b.height-m_node->getHeaderHeight()-24)*zoom));
    const auto visible = target.intersected(m_canvas->rect());
    if (visible.isEmpty() || target.width() < 40 || target.height() < 24) { hide(); return; }
    if (geometry() != target) setGeometry(target);
    QRegion clipped(visible.translated(-target.topLeft()));
    for (const auto& other : m_canvas->getScene().queryInRect(b)) {
        if (other == m_node || other->getZOrder() <= m_node->getZOrder()) continue;
        const auto occluder = other->getBounds();
        const auto screen = m_canvas->getCamera().worldToScreen(occluder.x, occluder.y,
            static_cast<float>(m_canvas->width()), static_cast<float>(m_canvas->height()));
        clipped -= QRegion(QRect(qRound(screen.x)-target.x(), qRound(screen.y)-target.y(),
                                 qRound(occluder.width*zoom), qRound(occluder.height*zoom)));
    }
    if (clipped.isEmpty()) { hide(); return; }
    if (mask() != clipped) setMask(clipped);
    if (zoom != m_styleZoom) {
        m_styleZoom = zoom;
        auto font = this->font(); font.setFamily("Segoe UI"); font.setPixelSize(std::max(5, qRound(14*zoom))); setFont(font);
        setStyleSheet(QString("QPlainTextEdit { background: #18202f; color: #ffffff; border: %1px solid transparent; border-radius: %2px; padding: %3px; }"
                              "QPlainTextEdit:focus { border-color: #2563eb; }")
            .arg(std::max(1, qRound(zoom))).arg(qRound(6*zoom)).arg(qRound(8*zoom)));
    }
    if (isHidden()) { show(); raise(); }
}
bool NodeTextOverlay::eventFilter(QObject* watched, QEvent* event) {
    if (watched == viewport()) {
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonRelease) {
            auto* mouse = static_cast<QMouseEvent*>(event);
            const bool startsPan = event->type() == QEvent::MouseButtonPress &&
                (mouse->button() == Qt::MiddleButton || (mouse->button() == Qt::LeftButton && mouse->modifiers().testFlag(Qt::AltModifier)));
            if (startsPan || m_forwardingPan) {
                if (startsPan) m_forwardingPan = true;
                const QPointF local = m_canvas->mapFromGlobal(mouse->globalPosition());
                QMouseEvent forwarded(event->type(), local, mouse->globalPosition(), mouse->button(), mouse->buttons(), mouse->modifiers());
                QApplication::sendEvent(m_canvas, &forwarded);
                if (event->type() == QEvent::MouseButtonRelease) m_forwardingPan = false;
                syncGeometry(); return true;
            }
        }
        if (event->type() == QEvent::Wheel) {
            auto* wheel = static_cast<QWheelEvent*>(event);
            if (wheel->modifiers().testFlag(Qt::ControlModifier)) {
                QWheelEvent forwarded(m_canvas->mapFromGlobal(wheel->globalPosition()), wheel->globalPosition(), wheel->pixelDelta(),
                    wheel->angleDelta(), wheel->buttons(), wheel->modifiers(), wheel->phase(), wheel->inverted());
                QApplication::sendEvent(m_canvas, &forwarded); syncGeometry(); return true;
            }
            QPlainTextEdit::eventFilter(watched, event);
            event->accept(); return true; // Text scrolling must not bubble into canvas zoom at a scroll limit.
        }
    }
    return QPlainTextEdit::eventFilter(watched, event);
}
}
