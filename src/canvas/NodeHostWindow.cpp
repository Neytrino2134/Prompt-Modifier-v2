#include "NodeHostWindow.h"
#include "CanvasWidget.h"
#include "NodeVisualGeometry.h"
#include <QCloseEvent>
#include <QIcon>
#include <QMouseEvent>
#include <QWindow>
#include <cmath>

namespace UI {

NodeHostWindow::NodeHostWindow(CanvasWidget *canvas, Canvas::EntityId nodeId)
    : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint), m_canvas(canvas), m_nodeId(nodeId) {
    setAttribute(Qt::WA_PaintOnScreen, true);
    setAttribute(Qt::WA_NativeWindow, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_InputMethodEnabled, true);
    setAttribute(Qt::WA_QuitOnClose, false); // closing the main window still quits the app
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAcceptDrops(true); // files, images and text dropped on the window go to its node
    setMinimumSize(240, 160);
    if (canvas && canvas->window())
        setWindowIcon(canvas->window()->windowIcon());
    m_resizeSettle.setSingleShot(true);
    m_resizeSettle.setInterval(150);
    connect(&m_resizeSettle, &QTimer::timeout, this, [this] {
        if (m_canvas)
            m_canvas->hostWindowResized(this, true);
    });
}

void NodeHostWindow::closeSilently() {
    m_silent = true;
    close();
}

Qt::Edges NodeHostWindow::edgesAt(QPointF pos) const {
    // Bands follow the clipped card outline: straight sides, and along the rounded corners a
    // wider diagonal zone, since the window's square corner pixels are cut away.
    constexpr double band = 7, cornerReach = 12;
    const double inset = Canvas::NodeVisualGeometry::frameInset, radius = Canvas::NodeVisualGeometry::frameRadius;
    const double left = pos.x() - inset, top = pos.y() - inset;
    const double right = width() - inset - pos.x(), bottom = height() - inset - pos.y();
    const double horizontal = std::min(left, right), vertical = std::min(top, bottom);
    const Qt::Edges diagonal = (left < right ? Qt::LeftEdge : Qt::RightEdge) | (top < bottom ? Qt::TopEdge : Qt::BottomEdge);
    if (horizontal < radius && vertical < radius) // the rounded corner: a band along the arc
        return std::hypot(radius - horizontal, radius - vertical) > radius - band ? diagonal : Qt::Edges();
    // Straight bands close to a corner resize diagonally too.
    if ((horizontal < band && vertical < radius + cornerReach) || (vertical < band && horizontal < radius + cornerReach))
        return diagonal;
    Qt::Edges edges;
    if (left < band) edges |= Qt::LeftEdge;
    if (right < band) edges |= Qt::RightEdge;
    if (top < band) edges |= Qt::TopEdge;
    if (bottom < band) edges |= Qt::BottomEdge;
    return edges;
}

bool NodeHostWindow::event(QEvent *event) {
    if (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonPress) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        const auto edges = edgesAt(mouse->position());
        if (edges && event->type() == QEvent::MouseMove && mouse->buttons() == Qt::NoButton) {
            const bool diagonal = (edges & (Qt::LeftEdge | Qt::RightEdge)) && (edges & (Qt::TopEdge | Qt::BottomEdge));
            const bool falling = edges == (Qt::LeftEdge | Qt::TopEdge) || edges == (Qt::RightEdge | Qt::BottomEdge);
            setCursor(diagonal ? (falling ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor)
                      : (edges & (Qt::LeftEdge | Qt::RightEdge)) ? Qt::SizeHorCursor : Qt::SizeVerCursor);
            return true;
        }
        if (edges && event->type() == QEvent::MouseButtonPress && mouse->button() == Qt::LeftButton &&
            windowHandle() && windowHandle()->startSystemResize(edges))
            return true;
    }
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove:
    case QEvent::Wheel:
    case QEvent::KeyPress:
    case QEvent::KeyRelease:
    case QEvent::InputMethod:
    case QEvent::Leave:
        if (m_canvas)
            m_canvas->routeHostWindowEvent(this, event);
        event->accept();
        return true;
    case QEvent::DragEnter:
    case QEvent::DragMove:
    case QEvent::DragLeave:
    case QEvent::Drop:
        if (m_canvas)
            m_canvas->routeHostWindowDrag(this, event);
        else
            event->ignore();
        return true;
    case QEvent::ShortcutOverride:
        event->accept(); // Typing in the node must not trigger application shortcuts.
        return true;
    case QEvent::Resize:
    case QEvent::Show: {
        // Clip the window to the node card's rounded outline so no square corners show; the clip
        // sits outside the card edge so the window border (drawn across that edge) stays whole.
        const qreal scale = devicePixelRatioF();
        const qreal outward = Canvas::NodeVisualGeometry::frameInset - 0.5;
        const int inset = qRound(0.5 * scale);
        const int diameter = qRound(2 * (Canvas::NodeVisualGeometry::frameRadius + outward) * scale);
        const int w = qRound(width() * scale), h = qRound(height() * scale);
        SetWindowRgn(reinterpret_cast<HWND>(winId()),
                     CreateRoundRectRgn(inset, inset, w - inset + 1, h - inset + 1, diameter, diameter), TRUE);
        if (m_canvas && event->type() == QEvent::Resize && isVisible()) {
            // Redraw just this window now, cheaply; full quality once the resize settles.
            m_canvas->hostWindowResized(this, false);
            m_resizeSettle.start();
        } else if (m_canvas) {
            m_canvas->update();
        }
        break;
    }
    case QEvent::Expose:
    case QEvent::UpdateRequest:
    case QEvent::Paint:
        // During a live resize each size step already redrew this window.
        if (m_canvas && !m_resizeSettle.isActive())
            m_canvas->update();
        break;
    default:
        break;
    }
    return QWidget::event(event);
}

void NodeHostWindow::closeEvent(QCloseEvent *event) {
    QWidget::closeEvent(event);
    if (m_silent || !m_canvas)
        return;
    // Closing the window returns the node to the canvas, as the mini-app did.
    if (auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_canvas->getScene().getEntity(m_nodeId)))
        m_canvas->returnNodeToCanvas(node);
}

QVariant NodeHostWindow::inputMethodQuery(Qt::InputMethodQuery query) const {
    return m_canvas ? m_canvas->hostWindowInputQuery(const_cast<NodeHostWindow *>(this), query)
                    : QWidget::inputMethodQuery(query);
}

} // namespace UI
