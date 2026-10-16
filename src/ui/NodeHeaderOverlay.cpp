#include "NodeHeaderOverlay.h"
#include "../canvas/CanvasWidget.h"
#include <QHBoxLayout>
#include <QPainter>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QApplication>

namespace UI {
namespace {
QIcon headerIcon(int kind, bool collapsed, int size, qreal dpr) {
    QPixmap image(qRound(size*dpr), qRound(size*dpr)); image.setDevicePixelRatio(dpr); image.fill(Qt::transparent);
    QPainter p(&image); p.setRenderHint(QPainter::Antialiasing); p.scale(size/24.0, size/24.0);
    p.setPen(QPen(UI::Theme::icon(QColor("#d5e2f0")), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (kind == 0) {
        QPolygonF arrow; arrow << QPointF(collapsed ? 9 : 6, collapsed ? 6 : 9) << QPointF(collapsed ? 15 : 12, collapsed ? 12 : 15)
                               << QPointF(collapsed ? 9 : 18, collapsed ? 18 : 9); p.drawPolyline(arrow);
    } else if (kind == 1) {
        QPolygonF pen; pen << QPointF(4, 20) << QPointF(5, 15) << QPointF(16, 4) << QPointF(20, 8) << QPointF(9, 19) << QPointF(4, 20);
        p.drawPolyline(pen); p.drawLine(QPointF(13, 7), QPointF(17, 11));
    } else {
        p.drawLine(QPointF(4, 7), QPointF(20, 7)); p.drawRect(QRectF(9, 3, 6, 4));
        QPolygonF bin; bin << QPointF(6, 7) << QPointF(7, 21) << QPointF(17, 21) << QPointF(18, 7); p.drawPolyline(bin);
        p.drawLine(QPointF(10, 11), QPointF(10, 17)); p.drawLine(QPointF(14, 11), QPointF(14, 17));
    }
    return QIcon(image);
}
}
NodeHeaderOverlay::NodeHeaderOverlay(CanvasWidget* canvas) : QWidget(canvas), m_canvas(canvas) {
    setObjectName("nodeHeaderOverlay"); setAttribute(Qt::WA_NativeWindow);
    auto* layout = new QHBoxLayout(this); layout->setContentsMargins(6, 2, 6, 2); layout->setSpacing(4);
    m_collapse = new QToolButton(this); m_collapse->setObjectName("collapseNodeButton");
    m_title = new QLabel(this); m_title->setObjectName("nodeHeaderTitle"); m_title->installEventFilter(this); m_title->setCursor(Qt::SizeAllCursor);
    m_titleEditor = new QLineEdit(this); m_titleEditor->setObjectName("nodeTitleEditor"); m_titleEditor->hide(); m_titleEditor->installEventFilter(this);
    m_rename = new QToolButton(this); m_rename->setObjectName("renameNodeButton"); m_rename->setToolTip("Переименовать");
    m_delete = new QToolButton(this); m_delete->setObjectName("deleteNodeButton"); m_delete->setToolTip("Удалить ноду");
    layout->addWidget(m_collapse); layout->addWidget(m_title, 1); layout->addWidget(m_titleEditor, 1); layout->addWidget(m_rename); layout->addWidget(m_delete);
    for (auto* button : {m_collapse, m_rename, m_delete}) { button->setAutoRaise(true); button->setFocusPolicy(Qt::NoFocus); }
    connect(m_rename, &QToolButton::clicked, this, &NodeHeaderOverlay::beginRename);
    connect(m_collapse, &QToolButton::clicked, this, [this]() { finishRename(); if (m_node) emit collapseRequested(m_node); });
    connect(m_delete, &QToolButton::clicked, this, [this]() { finishRename(); if (m_node) emit deleteRequested(m_node); });
    connect(m_titleEditor, &QLineEdit::returnPressed, this, [this]() { finishRename(); });
    connect(m_titleEditor, &QLineEdit::editingFinished, this, [this]() { finishRename(); });
    hide();
}
void NodeHeaderOverlay::attach(std::shared_ptr<Canvas::NodeEntity> node) {
    if (node != m_node) { finishRename(); m_node = std::move(node); m_styleZoom = -1; }
    syncGeometry();
}
void NodeHeaderOverlay::beginRename() {
    if (!m_node || m_renaming) return;
    m_renaming = true; m_titleEditor->setText(QString::fromStdString(m_node->getTitle()));
    m_title->hide(); m_titleEditor->show(); m_titleEditor->setFocus(); m_titleEditor->selectAll();
}
void NodeHeaderOverlay::finishRename(bool accept) {
    if (!m_renaming) return;
    const auto node = m_node; const auto title = m_titleEditor->text().trimmed(); m_renaming = false;
    m_titleEditor->hide(); m_title->show();
    if (accept && node && !title.isEmpty() && title != QString::fromStdString(node->getTitle())) emit renameRequested(node, title);
    syncGeometry();
}
void NodeHeaderOverlay::syncGeometry() {
    if (!m_node || m_node->getKind() == Canvas::NodeKind::RerouteDot || m_canvas->getScene().getEntity(m_node->getId()) != m_node ||
        m_canvas->getCamera().getZoom() < 0.35f) { hide(); return; }
    const auto b = m_node->getBounds(); const auto zoom = m_canvas->getCamera().getZoom();
    const auto point = m_canvas->getCamera().worldToScreen(b.x+4, b.y+2, static_cast<float>(m_canvas->width()), static_cast<float>(m_canvas->height()));
    const QRect target(qRound(point.x), qRound(point.y), qRound((b.width-8)*zoom), qRound((m_node->getHeaderHeight()-4)*zoom));
    const auto visible = target.intersected(m_canvas->rect());
    if (visible.isEmpty() || target.width() < 90 || target.height() < 14) { hide(); return; }
    if (geometry() != target) setGeometry(target);
    QRegion clipped(visible.translated(-target.topLeft()));
    for (const auto& other : m_canvas->getScene().queryInRect(b)) {
        if (other == m_node || other->getZOrder() <= m_node->getZOrder()) continue;
        const auto o = other->getBounds(); const auto s = m_canvas->getCamera().worldToScreen(o.x, o.y, static_cast<float>(m_canvas->width()), static_cast<float>(m_canvas->height()));
        clipped -= QRegion(QRect(qRound(s.x)-target.x(), qRound(s.y)-target.y(), qRound(o.width*zoom), qRound(o.height*zoom)));
    }
    if (clipped.isEmpty()) { hide(); return; }
    if (mask() != clipped) setMask(clipped);
    const auto color = m_node->getHeaderColor(); const auto background = QColor::fromRgbF(color.x, color.y, color.z).name();
    const auto themeRevision=qulonglong(UI::Theme::revision);
    const bool styleChanged = zoom != m_styleZoom || background != m_background || property("themeRevision").toULongLong()!=themeRevision;
    setProperty("themeRevision",themeRevision);
    if (styleChanged) {
        m_styleZoom = zoom; m_background = background;
        auto font = this->font(); font.setFamily("Segoe UI"); font.setPixelSize(std::max(5, qRound(14*zoom))); font.setBold(true); setFont(font);
        setStyleSheet("QWidget#nodeHeaderOverlay { background: " + background + "; color: white; } QLabel { color: white; background: transparent; }"
            "QToolButton { border: none; background: transparent; } QToolButton:hover { background: rgba(255,255,255,35); }"
            "QLineEdit { color: white; background: #18202f; border: 1px solid #93c5fd; padding: 1px; }");
        auto* layout = this->layout(); layout->setContentsMargins(qRound(6*zoom), qRound(2*zoom), qRound(6*zoom), qRound(2*zoom));
        const int size = std::max(10, qRound(24*zoom)), iconSize = std::max(8, qRound(16*zoom));
        for (auto* button : {m_collapse, m_rename, m_delete}) { button->setFixedSize(size, size); button->setIconSize({iconSize, iconSize}); }
        m_rename->setIcon(headerIcon(1, false, iconSize, devicePixelRatioF())); m_delete->setIcon(headerIcon(2, false, iconSize, devicePixelRatioF()));
    }
    if (styleChanged || m_iconCollapsed != m_node->isCollapsed()) {
        m_iconCollapsed = m_node->isCollapsed();
        m_collapse->setIcon(headerIcon(0, m_iconCollapsed, std::max(8, qRound(16*zoom)), devicePixelRatioF()));
    }
    m_collapse->setToolTip(m_node->isCollapsed() ? "Развернуть" : "Свернуть");
    if (!m_renaming) m_title->setText(fontMetrics().elidedText(QString::fromStdString(m_node->getTitle()), Qt::ElideRight, std::max(1, m_title->width())));
    if (isHidden()) { show(); raise(); }
}
void NodeHeaderOverlay::forwardMouse(QMouseEvent* event) {
    const auto local = m_canvas->mapFromGlobal(event->globalPosition());
    QMouseEvent forwarded(event->type(), local, event->globalPosition(), event->button(), event->buttons(), event->modifiers());
    QApplication::sendEvent(m_canvas, &forwarded);
}
bool NodeHeaderOverlay::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_titleEditor && event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) { finishRename(false); return true; }
    if (watched == m_title) {
        if (event->type() == QEvent::MouseButtonDblClick) { mouseDoubleClickEvent(static_cast<QMouseEvent*>(event)); return true; }
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonRelease) { forwardMouse(static_cast<QMouseEvent*>(event)); return true; }
    }
    return QWidget::eventFilter(watched, event);
}
void NodeHeaderOverlay::mousePressEvent(QMouseEvent* event) { forwardMouse(event); }
void NodeHeaderOverlay::mouseMoveEvent(QMouseEvent* event) { forwardMouse(event); }
void NodeHeaderOverlay::mouseReleaseEvent(QMouseEvent* event) { forwardMouse(event); }
void NodeHeaderOverlay::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && !event->modifiers().testFlag(Qt::AltModifier) && m_node) {
        QMouseEvent release(QEvent::MouseButtonRelease, event->position(), event->globalPosition(), Qt::LeftButton, Qt::NoButton, event->modifiers());
        forwardMouse(&release); finishRename(); emit collapseRequested(m_node);
    }
}
}
