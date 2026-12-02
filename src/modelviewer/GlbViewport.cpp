#include "GlbViewport.h"
#include "GlbProjection.h"
#include <QBoxLayout>
#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace ModelViewer {
GlbViewport::GlbViewport(QWidget* parent) : QWidget(parent) {
    setObjectName("glbViewport");
    setMinimumSize(220,180);
    m_options.backgroundColor = QColor("#383a3e");
    m_options.meshColor = QColor("#b7c3d6");
    auto* controls = new QHBoxLayout(this);
    controls->setContentsMargins(8,8,8,8);
    controls->setAlignment(Qt::AlignTop | Qt::AlignRight);
    const auto button = [this, controls](const QString& label, const QString& tip, bool toggle) {
        auto* button = new QToolButton(this);
        button->setText(label);
        button->setToolTip(tip);
        button->setCheckable(toggle);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet("QToolButton{background:#172336;color:#cfdbed;border:1px solid #344965;border-radius:5px;padding:4px 8px;}"
                              "QToolButton:hover,QToolButton:checked{background:#075782;color:white;}");
        controls->addWidget(button);
        return button;
    };
    connect(button(tr("Perspective"), tr("Switch between orthographic and perspective projection"), true),
            &QToolButton::toggled, this, [this](bool on) { m_options.perspective = on; refresh(); });
    connect(button(tr("Wireframe"), tr("Show triangle edges"), true),
            &QToolButton::toggled, this, [this](bool on) { m_options.wireframe = on; refresh(); });
    connect(button(tr("Reset"), tr("Reset orbit, pan and zoom"), false), &QToolButton::clicked, this, &GlbViewport::resetView);
    connect(&m_preview, &GlbPreviewSession::changed, this, [this] { update(); });
    m_preview.setEnabled(false);
}

void GlbViewport::setSource(const QString& path, bool reload) {
    if (m_preview.source() != path) {
        m_options.yaw = 0.f;
        m_options.pitch = 20.f;
        m_options.distance = 2.5f;
        m_options.panX = m_options.panY = 0.f;
        emit zoomChanged(zoom());
    }
    m_preview.setSource(path, reload);
    refresh();
    update();
}

void GlbViewport::setBackground(const QColor& color) {
    if (!color.isValid()) return;
    m_options.backgroundColor = color;
    refresh();
    update();
}

double GlbViewport::zoom() const { return 2.5 / m_options.distance; }

void GlbViewport::setZoom(double zoomFactor) {
    m_options.distance = float(std::clamp(2.5 / std::max(.01, zoomFactor), double(minDistance), 12.));
    refresh();
    emit zoomChanged(zoom());
}

void GlbViewport::resetView() {
    m_options.yaw = 0.f;
    m_options.pitch = 20.f;
    m_options.panX = m_options.panY = 0.f;
    setZoom(1.);
}

void GlbViewport::refresh() {
    m_options.width = qRound(width()*devicePixelRatioF());
    m_options.height = qRound(height()*devicePixelRatioF());
    m_preview.request(m_options);
}

void GlbViewport::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(),m_options.backgroundColor);
    if (!m_preview.frame().isNull()) {
        const auto size = m_preview.frame().size().scaled(this->size(),Qt::KeepAspectRatio);
        const QRect target((width()-size.width())/2,(height()-size.height())/2,size.width(),size.height());
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(target,m_preview.frame());
        return;
    }
    const auto message = !m_preview.error().isEmpty() ? m_preview.error()
        : m_preview.source().isEmpty() ? tr("No GLB selected") : tr("Loading GLB…");
    painter.setPen(QColor("#b9c8da"));
    painter.drawText(rect().adjusted(16,36,-16,-16), Qt::AlignCenter | Qt::TextWordWrap, message);
}

void GlbViewport::resizeEvent(QResizeEvent*) { refresh(); }
void GlbViewport::showEvent(QShowEvent*) { m_preview.setEnabled(true); refresh(); }
void GlbViewport::hideEvent(QHideEvent*) { m_preview.setEnabled(false); }

void GlbViewport::mousePressEvent(QMouseEvent* event) {
    if (m_preview.source().isEmpty() || m_dragging || m_panning) return;
    if (event->button() == Qt::LeftButton) m_dragging = true;
    else if (event->button() == Qt::RightButton) m_panning = true, m_panMoved = false;
    else return;
    m_last = event->position();
    setCursor(m_panning ? Qt::SizeAllCursor : Qt::ClosedHandCursor);
    event->accept();
}
void GlbViewport::mouseMoveEvent(QMouseEvent* event) {
    if (!m_dragging && !m_panning) return;
    const auto delta = event->position()-m_last;
    m_last = event->position();
    if (m_panning) {
        // Right-drag pans: the model follows the cursor at the current zoom.
        const float step = panPerPixel(QSize(m_options.width, m_options.height), m_options.distance) *
                           float(devicePixelRatioF());
        m_options.panX += float(delta.x()) * step;
        m_options.panY -= float(delta.y()) * step;
        m_panMoved = m_panMoved || !delta.isNull();
        refresh();
        return;
    }
    m_options.yaw = std::remainder(m_options.yaw + float(delta.x()) * .55f, 360.f);
    m_options.pitch = std::clamp(m_options.pitch + float(delta.y()) * .55f, -89.f, 89.f);
    refresh();
}
void GlbViewport::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) m_dragging = false;
    if (event->button() == Qt::RightButton) m_panning = false;
    if (!m_dragging && !m_panning) unsetCursor();
}
void GlbViewport::contextMenuEvent(QContextMenuEvent* event) {
    // A right-drag that panned must not also open the parent's context menu.
    if (m_panMoved) { m_panMoved = false; event->accept(); return; }
    event->ignore();
}
void GlbViewport::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) resetView();
}
void GlbViewport::wheelEvent(QWheelEvent* event) {
    if (m_preview.source().isEmpty() || event->angleDelta().y() == 0) return;
    setZoom(zoom()*std::pow(1.16,event->angleDelta().y()/120.));
    event->accept();
}
}
