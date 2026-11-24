#include "NodePieMenu.h"
#include "NodeDockCatalog.h"
#include "ThemePalette.h"
#include "VectorIcons.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QCursor>
#include <QVariantAnimation>
#include <QHash>
#include <QTimer>
#include <QFontMetrics>
#include <QtMath>
#include <cmath>

namespace UI {
namespace {
// Ring geometry, logical pixels from the menu centre.
constexpr double kHub = 34;        // centre disc; releasing here does nothing
constexpr double kGroupIn = 40, kGroupOut = 102;
constexpr double kNodeIn = 110, kNodeOut = 160;
constexpr double kNodeStep = 25;   // degrees per node cell in the outer arc
constexpr double kGap = 1.6;       // degrees left between neighbouring cells
constexpr double kReach = 24;      // pointer may run this far past the node arc
constexpr int kWidth = 840, kHeight = 640;
constexpr int kOpenMs = 140, kRingMs = 120;
constexpr int kSwitchMs = 150;    // rest time on another group before its nodes replace the open arc

QPointF polar(double angleDeg, double radius) { // 0 = up, clockwise
    const double a = qDegreesToRadians(angleDeg);
    return {std::sin(a) * radius, -std::cos(a) * radius};
}
double angleOf(const QPointF& v) {
    double a = qRadiansToDegrees(std::atan2(v.x(), -v.y()));
    return a < 0 ? a + 360 : a;
}
double angleDiff(double a, double b) {
    double d = std::fmod(a - b + 540.0, 360.0) - 180.0;
    return std::abs(d);
}
// Annular wedge from a0 to a1 (clockwise degrees, 0 = up).
QPainterPath wedge(double a0, double a1, double r0, double r1) {
    QPainterPath path;
    const QRectF outer(-r1, -r1, 2 * r1, 2 * r1), inner(-r0, -r0, 2 * r0, 2 * r0);
    path.moveTo(polar(a0, r1));
    path.arcTo(outer, 90 - a0, -(a1 - a0));
    path.lineTo(polar(a1, r0));
    path.arcTo(inner, 90 - a1, a1 - a0);
    path.closeSubpath();
    return path;
}
QPixmap iconPixmap(IconType type, int size, const QColor& color, qreal dpr) {
    static QHash<QString, QPixmap> cache;
    const QString key = QString::number(int(type)) + '/' + QString::number(size) + '/' + color.name() + '/' + QString::number(dpr);
    if (auto it = cache.constFind(key); it != cache.cend()) return *it;
    QPixmap pm = VectorIcons::getPixmap(type, qRound(size * dpr), color.name());
    pm.setDevicePixelRatio(dpr);
    cache.insert(key, pm);
    return pm;
}
QColor surface() { return Theme::color(QColor(15, 23, 36, 240)); }
QColor surfaceHover() { return Theme::color(QColor(28, 40, 58, 245)); }
QColor outline() { return QColor(255, 255, 255, 28); }
QColor textColor() { return QColor("#e2e8f0"); }
QColor mutedColor() { return QColor("#94a3b8"); }
QColor accentFill(int alpha) { QColor c = Theme::primary(); c.setAlpha(alpha); return c; }
} // namespace

NodePieMenu::NodePieMenu(QWidget* parent)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_NoSystemBackground);
    setMouseTracking(true);
    setFixedSize(kWidth, kHeight);
    setFocusPolicy(Qt::StrongFocus);

    m_openAnim = new QVariantAnimation(this);
    m_openAnim->setDuration(kOpenMs);
    m_openAnim->setEasingCurve(QEasingCurve::OutCubic);
    m_openAnim->setStartValue(0.0);
    m_openAnim->setEndValue(1.0);
    connect(m_openAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) { m_open = v.toDouble(); update(); });

    m_ringAnim = new QVariantAnimation(this);
    m_ringAnim->setDuration(kRingMs);
    m_ringAnim->setEasingCurve(QEasingCurve::OutCubic);
    m_ringAnim->setStartValue(0.0);
    m_ringAnim->setEndValue(1.0);
    connect(m_ringAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) { m_ring = v.toDouble(); update(); });

    m_switchTimer = new QTimer(this);
    m_switchTimer->setSingleShot(true);
    m_switchTimer->setInterval(kSwitchMs);
    connect(m_switchTimer, &QTimer::timeout, this, [this] {
        if (m_pendingGroup >= 0 && m_pendingGroup == m_hoverGroup) expandGroup(m_pendingGroup);
        m_pendingGroup = -1;
    });
}

void NodePieMenu::expandGroup(int group) {
    m_switchTimer->stop();
    m_pendingGroup = -1;
    if (group == m_group) return;
    m_group = group;
    m_ring = 0;
    m_ringAnim->stop();
    m_ringAnim->start();
    update();
}

void NodePieMenu::showAt(const QPoint& screenPos, const Canvas::Point2D& worldPos) {
    m_worldPos = worldPos;
    m_group = m_hoverGroup = m_hoverNode = m_pendingGroup = -1;
    m_switchTimer->stop();
    m_open = 0;
    m_ring = 0;
    move(screenPos - QPoint(kWidth / 2, kHeight / 2));
    show();
    raise();
    activateWindow();
    setFocus();
    m_openAnim->stop();
    m_openAnim->start();
}

double NodePieMenu::groupAngle(int group) const {
    return group * 360.0 / double(dockNodeGroups().size());
}

double NodePieMenu::nodeAngle(int group, int node) const {
    const int count = int(dockNodeGroups()[size_t(group)].nodes.size());
    return groupAngle(group) + (node - (count - 1) * 0.5) * kNodeStep;
}

void NodePieMenu::updateHover(const QPointF& local) {
    const QPointF v = local - QPointF(width() / 2.0, height() / 2.0);
    const double dist = std::hypot(v.x(), v.y());
    const double angle = angleOf(v);
    const int groups = int(dockNodeGroups().size());
    int hoverGroup = -1, hoverNode = -1;
    if (dist >= kHub && dist <= kGroupOut + (kNodeIn - kGroupOut) / 2) {
        hoverGroup = int(std::floor(std::fmod(angle + 180.0 / groups, 360.0) / (360.0 / groups))) % groups;
    } else if (dist > kGroupOut && dist <= kNodeOut + kReach && m_group >= 0) {
        const int count = int(dockNodeGroups()[size_t(m_group)].nodes.size());
        for (int i = 0; i < count; ++i)
            if (angleDiff(angle, nodeAngle(m_group, i)) <= kNodeStep / 2) { hoverNode = i; break; }
    }
    if (hoverGroup < 0 || hoverGroup == m_group) {
        m_switchTimer->stop();
        m_pendingGroup = -1;
    } else if (m_group < 0) {
        expandGroup(hoverGroup); // the first group opens at once
    } else if (hoverGroup != m_pendingGroup) {
        m_pendingGroup = hoverGroup; // crossing a neighbour on the way out must not swap the arc
        m_switchTimer->start();
    }
    if (hoverGroup != m_hoverGroup || hoverNode != m_hoverNode) {
        m_hoverGroup = hoverGroup;
        m_hoverNode = hoverNode;
        update();
    }
}

void NodePieMenu::commit() {
    if (m_group >= 0 && m_hoverNode >= 0) {
        const auto kind = dockNodeGroups()[size_t(m_group)].nodes[size_t(m_hoverNode)].kind;
        const auto world = m_worldPos;
        close();
        emit nodeChosen(kind, world);
        return;
    }
    close();
}

void NodePieMenu::mouseMoveEvent(QMouseEvent* event) {
    updateHover(event->position());
}

void NodePieMenu::mousePressEvent(QMouseEvent* event) {
    // Also usable by clicking (e.g. when Tab was released before the menu opened).
    updateHover(event->position());
    if (event->button() == Qt::LeftButton && m_hoverGroup >= 0) { expandGroup(m_hoverGroup); return; } // a click on a group only expands it
    commit();
}

void NodePieMenu::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) { close(); return; }
    event->accept(); // Tab auto-repeat and other keys are swallowed while the menu is open
}

void NodePieMenu::keyReleaseEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Tab && !event->isAutoRepeat()) {
        updateHover(mapFromGlobal(QCursor::pos()));
        commit();
        return;
    }
    event->accept();
}

void NodePieMenu::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const qreal dpr = devicePixelRatioF();
    const auto& groups = dockNodeGroups();
    const int groupCount = int(groups.size());
    const double half = 180.0 / groupCount;

    p.translate(width() / 2.0, height() / 2.0);
    p.setOpacity(m_open);
    const double scale = 0.86 + 0.14 * m_open;
    p.scale(scale, scale);

    // Group ring.
    for (int i = 0; i < groupCount; ++i) {
        const double a = groupAngle(i);
        const auto path = wedge(a - half + kGap / 2, a + half - kGap / 2, kGroupIn, kGroupOut);
        const bool hovered = i == m_hoverGroup, expanded = i == m_group;
        p.setPen(QPen(hovered ? accentFill(200) : outline(), 1));
        p.setBrush(hovered ? surfaceHover() : surface());
        p.drawPath(path);
        if (hovered || expanded) {
            p.setPen(Qt::NoPen);
            p.setBrush(accentFill(hovered ? 70 : 40));
            p.drawPath(path);
        }
        const QPointF c = polar(a, (kGroupIn + kGroupOut) / 2);
        const QColor ic = hovered || expanded ? QColor("#ffffff") : QColor("#cbd5e1");
        const QPixmap pm = iconPixmap(groups[size_t(i)].icon, 18, ic, dpr * scale);
        p.drawPixmap(QRectF(c.x() - 9, c.y() - 9, 18, 18), pm, QRectF(QPointF(), QSizeF(pm.size())));
    }

    // Hub with the group name.
    p.setPen(QPen(outline(), 1));
    p.setBrush(surface());
    p.drawEllipse(QPointF(), kHub - 4, kHub - 4);
    QFont f = font();
    f.setPixelSize(10);
    f.setBold(true);
    p.setFont(f);
    p.setPen(m_group >= 0 ? textColor() : mutedColor());
    const QString hubText = m_group >= 0 ? QString::fromUtf8(groups[size_t(m_group)].title) : QStringLiteral("Add");
    const QRectF hubRect(-(kHub - 6), -8, 2 * (kHub - 6), 16);
    p.drawText(hubRect, Qt::AlignCenter, QFontMetrics(f).elidedText(hubText, Qt::ElideRight, int(hubRect.width())));

    // Node arc of the expanded group.
    if (m_group >= 0) {
        const auto& nodes = groups[size_t(m_group)].nodes;
        const double grow = (1 - m_ring) * -10;
        p.save();
        p.setOpacity(m_open * m_ring);
        for (int i = 0; i < int(nodes.size()); ++i) {
            const double a = nodeAngle(m_group, i);
            const auto path = wedge(a - kNodeStep / 2 + kGap / 2, a + kNodeStep / 2 - kGap / 2,
                                    kNodeIn + grow, kNodeOut + grow);
            const bool hovered = i == m_hoverNode;
            p.setPen(QPen(hovered ? accentFill(220) : outline(), 1));
            p.setBrush(hovered ? surfaceHover() : surface());
            p.drawPath(path);
            if (hovered) {
                p.setPen(Qt::NoPen);
                p.setBrush(accentFill(80));
                p.drawPath(path);
            }
            const QPointF c = polar(a, (kNodeIn + kNodeOut) / 2 + grow);
            const QPixmap pm = iconPixmap(nodes[size_t(i)].icon, 18, hovered ? QColor("#ffffff") : QColor("#cbd5e1"), dpr * scale);
            p.drawPixmap(QRectF(c.x() - 9, c.y() - 9, 18, 18), pm, QRectF(QPointF(), QSizeF(pm.size())));
        }
        p.restore();

        // Tooltip of the hovered node: the dock button's text, outside the arc.
        if (m_hoverNode >= 0 && m_ring > 0.5) {
            const QStringList lines = nodes[size_t(m_hoverNode)].tooltip().split('\n');
            QFont titleFont = font(), bodyFont = font();
            titleFont.setPixelSize(12);
            titleFont.setBold(true);
            bodyFont.setPixelSize(11);
            const QFontMetrics tm(titleFont), bm(bodyFont);
            const int maxW = 240, pad = 9;
            int w = tm.horizontalAdvance(lines.value(0));
            QRect bodyBounds;
            const QString body = lines.mid(1).join('\n');
            if (!body.isEmpty()) {
                bodyBounds = bm.boundingRect(QRect(0, 0, maxW, 1000), Qt::TextWordWrap, body);
                w = std::max(w, bodyBounds.width());
            }
            w = std::min(w, maxW) + 2 * pad;
            const int h = tm.height() + (body.isEmpty() ? 0 : bodyBounds.height() + 3) + 2 * pad;
            const double a = nodeAngle(m_group, m_hoverNode);
            const QPointF dir = polar(a, 1.0);
            const QPointF anchor = polar(a, kNodeOut + 12);
            QRectF box(0, 0, w, h);
            box.moveCenter(anchor + QPointF(dir.x() * w / 2, dir.y() * h / 2));
            p.setPen(QPen(outline(), 1));
            p.setBrush(surface());
            p.drawRoundedRect(box, 7, 7);
            p.setFont(titleFont);
            p.setPen(textColor());
            const QRectF inner = box.adjusted(pad, pad, -pad, -pad);
            p.drawText(QRectF(inner.left(), inner.top(), inner.width(), tm.height()), Qt::AlignLeft | Qt::AlignVCenter,
                       tm.elidedText(lines.value(0), Qt::ElideRight, int(inner.width())));
            if (!body.isEmpty()) {
                p.setFont(bodyFont);
                p.setPen(mutedColor());
                p.drawText(QRectF(inner.left(), inner.top() + tm.height() + 3, inner.width(), bodyBounds.height()),
                           Qt::TextWordWrap, body);
            }
        }
    }
}

} // namespace UI
