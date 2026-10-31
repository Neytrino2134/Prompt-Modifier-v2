#include "NodeHostWindow.h"
#include "CanvasWidget.h"
#include "NodeVisualGeometry.h"
#include <QCloseEvent>
#include <QIcon>
#include <QMouseEvent>
#include <QWindow>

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
    setMinimumSize(240, 160);
    if (canvas && canvas->window())
        setWindowIcon(canvas->window()->windowIcon());
}

void NodeHostWindow::closeSilently() {
    m_silent = true;
    close();
}

Qt::Edges NodeHostWindow::edgesAt(QPointF pos) const {
    constexpr double band = 6;
    Qt::Edges edges;
    if (pos.x() < band) edges |= Qt::LeftEdge;
    if (pos.x() >= width() - band) edges |= Qt::RightEdge;
    if (pos.y() < band) edges |= Qt::TopEdge;
    if (pos.y() >= height() - band) edges |= Qt::BottomEdge;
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
    case QEvent::ShortcutOverride:
        event->accept(); // Typing in the node must not trigger application shortcuts.
        return true;
    case QEvent::Resize:
    case QEvent::Show: {
        // Clip the window to the node card's rounded outline so no square corners show.
        const qreal scale = devicePixelRatioF();
        const int inset = qRound(Canvas::NodeVisualGeometry::frameInset * scale);
        const int diameter = qRound(2 * Canvas::NodeVisualGeometry::frameRadius * scale);
        const int w = qRound(width() * scale), h = qRound(height() * scale);
        SetWindowRgn(reinterpret_cast<HWND>(winId()),
                     CreateRoundRectRgn(inset, inset, w - inset + 1, h - inset + 1, diameter, diameter), TRUE);
        if (m_canvas)
            m_canvas->update();
        break;
    }
    case QEvent::Expose:
    case QEvent::UpdateRequest:
    case QEvent::Paint:
        if (m_canvas)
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
