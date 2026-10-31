#include "NodeHostWindow.h"
#include "CanvasWidget.h"
#include <QCloseEvent>
#include <QIcon>

namespace UI {

NodeHostWindow::NodeHostWindow(CanvasWidget *canvas, Canvas::EntityId nodeId)
    : QWidget(nullptr, Qt::Window), m_canvas(canvas), m_nodeId(nodeId) {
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

bool NodeHostWindow::event(QEvent *event) {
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
    case QEvent::Show:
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
