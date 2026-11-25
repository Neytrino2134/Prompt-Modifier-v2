#include "IconPixelEditor.h"
#include "DialogChrome.h"
#include "Localization.h"
#include "ThemePalette.h"
#include "UiDesign.h"
#include "VectorIcons.h"
#include "ShortcutRegistry.h"
#include "core/icon/IconEncoder.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QGuiApplication>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>
#include <QResizeEvent>
#include <QUrl>
#include <QWheelEvent>
#include <QVBoxLayout>
#include <cmath>
#include <functional>
#include <vector>

namespace UI {
namespace {
// Colours follow the active application theme.
QColor tc(const char* hex) { return Theme::color(QColor(hex)); }

enum class Tool { Hand, Zoom, Pencil, Picker, Eraser, Smudge, RectSelect, Wand, Fill };

// Source picture preview: a click reports the position inside the shown (aspect-fitted) picture.
class SourceLabel final : public QLabel {
public:
    using QLabel::QLabel;
    std::function<void(QPointF)> clicked;   // 0..1 within the shown picture
    QRectF shown;                            // picture rectangle inside the label
protected:
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton && shown.contains(e->position()) && clicked)
            clicked(QPointF((e->position().x() - shown.x()) / shown.width(), (e->position().y() - shown.y()) / shown.height()));
    }
};


QIcon toolIcon(Tool tool, const QColor& color) {
    if (tool == Tool::Hand) return VectorIcons::get(IconType::Hand, 22, color.name(), "#ffffff", "#ffffff");
    if (tool == Tool::Zoom) return VectorIcons::get(IconType::Search, 22, color.name(), "#ffffff", "#ffffff");
    const auto draw = [&](const QColor& c) {
        QPixmap pixmap(44, 44);
        pixmap.setDevicePixelRatio(2.0);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(c, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        if (tool == Tool::Pencil) {
            QPolygonF body;
            body << QPointF(15.5, 3.5) << QPointF(19, 7) << QPointF(8, 18) << QPointF(4, 19) << QPointF(5, 15);
            p.drawPolygon(body);
            p.drawLine(QPointF(13, 6), QPointF(17, 10));
        } else if (tool == Tool::Picker) {
            p.drawEllipse(QPointF(15.5, 6.5), 3.2, 3.2);
            p.drawLine(QPointF(13.5, 8.5), QPointF(5.5, 16.5));
            p.drawLine(QPointF(5.5, 16.5), QPointF(4, 19));
            p.drawLine(QPointF(4, 19), QPointF(6.5, 17.5));
            p.drawLine(QPointF(12, 4), QPointF(18, 10));
        } else if (tool == Tool::Smudge) {   // finger with a smear trail
            p.save();
            p.translate(14, 7.5);
            p.rotate(35);
            p.drawRoundedRect(QRectF(-2.8, -5.5, 5.6, 11), 2.8, 2.8);
            p.restore();
            p.drawLine(QPointF(3.5, 13.5), QPointF(9, 11.5));
            p.drawLine(QPointF(4.5, 17), QPointF(11, 14.5));
            p.drawLine(QPointF(7, 19.5), QPointF(12.5, 17.5));
        } else if (tool == Tool::RectSelect) {   // dashed marquee
            QPen dashed(c, 1.6, Qt::CustomDashLine, Qt::FlatCap);
            dashed.setDashPattern({2.2, 1.5});
            p.setPen(dashed);
            p.drawRect(QRectF(3.5, 5, 15, 12));
        } else if (tool == Tool::Wand) {         // stick with a sparkle at its tip
            p.drawLine(QPointF(4, 18.5), QPointF(12, 10.5));
            p.drawLine(QPointF(15, 2.5), QPointF(15, 5));
            p.drawLine(QPointF(15, 10), QPointF(15, 12.5));
            p.drawLine(QPointF(10, 7.5), QPointF(12.3, 7.5));
            p.drawLine(QPointF(17.7, 7.5), QPointF(20, 7.5));
            p.drawLine(QPointF(17, 5.5), QPointF(18.6, 3.9));
        } else if (tool == Tool::Fill) {         // tilted bucket with a drop
            p.drawPolygon(QPolygonF() << QPointF(3, 11) << QPointF(10, 4) << QPointF(16.5, 10.5) << QPointF(9.5, 17.5));
            p.drawLine(QPointF(3.5, 11), QPointF(16, 11));
            p.drawLine(QPointF(7, 2.5), QPointF(10.5, 6));
            QPainterPath drop(QPointF(18.5, 13));
            drop.quadTo(QPointF(22, 18), QPointF(18.5, 19));
            drop.quadTo(QPointF(15, 18), QPointF(18.5, 13));
            p.fillPath(drop, c);
        } else {
            p.translate(11, 11);
            p.rotate(-38);
            p.drawRoundedRect(QRectF(-8, -4.5, 16, 9), 2, 2);
            p.drawLine(QPointF(-1.5, -4.5), QPointF(-1.5, 4.5));
            p.setBrush(c);
            p.drawRect(QRectF(-8, -4.5, 6.5, 9));
        }
        return pixmap;
    };
    QIcon icon;
    icon.addPixmap(draw(color), QIcon::Normal, QIcon::Off);
    icon.addPixmap(draw(Qt::white), QIcon::Normal, QIcon::On);
    return icon;
}
}

class IconPixelCanvas final : public QWidget {
public:
    explicit IconPixelCanvas(int size, QWidget* parent) : QWidget(parent), m_size(size) {
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
        setMinimumSize(320, 320);
        m_image = QImage(size, size, QImage::Format_ARGB32);
        m_image.fill(Qt::transparent);
        setTool(Tool::Pencil);
    }
    std::function<void()> changed;
    std::function<void(const QColor&)> picked;
    QColor color{255, 255, 255, 255};
    int brush = 1;

    const QImage& image() const { return m_image; }
    void setTool(Tool tool) {
        m_tool = tool;
        updateCursor();
    }
    void setImage(const QImage& image, bool recordUndo) {
        if (recordUndo) pushUndo();
        m_image = image.convertToFormat(QImage::Format_ARGB32);
        update();
        if (changed) changed();
    }
    void holdHand(bool on) {
        if (on == m_held) return;
        m_held = on;
        if (on) { m_previousTool = m_tool; m_tool = Tool::Hand; }
        else m_tool = m_previousTool;
        updateCursor();
    }
    int smudgeStrength = 85;   // % of the carried colour left in each pixel the finger passes
    std::function<void(int)> strengthChanged;
    int smudgeBlend = 15;      // % the carried colour drifts towards the pixels it passes over
    // Alt or Ctrl held: the eyedropper works until released. The real keyboard state is queried, so a
    // missed key event (for example Alt taken by the window menu) cannot leave the tool stuck or dead.
    void syncModifiers() {
        if (m_stroking || m_panning || m_dolly || m_selecting) return;
        const auto mods = QGuiApplication::queryKeyboardModifiers();
        holdPicker(mods.testFlag(Qt::AltModifier));
    }
    void holdPicker(bool on) {
        if (on == m_altHeld) return;
        m_altHeld = on;
        if (on) { m_altPrevious = m_tool; m_tool = Tool::Picker; }
        else m_tool = m_held ? Tool::Hand : m_altPrevious;
        if (!on && m_held) m_previousTool = m_altPrevious;
        updateCursor();
    }
    void stepBrush(int delta) { brush = std::clamp(brush + delta, 1, std::max(1, m_size / 4)); if (brushChanged) brushChanged(brush); }
    std::function<void(int)> brushChanged;
    // Selection: empty = nothing selected. While something is selected every painting tool stays inside it.
    int tolerance = 32;        // 0-255: largest channel difference the magic wand and the fill still accept
    bool contiguous = true;    // wand / fill: only the connected area, or every matching pixel
    bool hasSelection() const { return !m_selection.empty(); }
    void clearSelection() { m_selecting = false; if (m_selection.empty()) return; m_selection.clear(); update(); }
    void selectAll() { m_selection.assign(size_t(m_size) * m_size, 1); update(); }
    void fillSelection(const QColor& fill) {
        if (m_selection.empty()) return;
        pushUndo();
        fillMask(m_selection, fill);
        update();
        if (changed) changed();
    }
    bool undo() { return step(m_undo, m_redo); }
    bool redo() { return step(m_redo, m_undo); }
    void fit() {
        m_zoom = std::max(1.0, std::floor(std::min(width() - 32, height() - 32) / double(m_size)));
        m_offset = QPointF((width() - m_size * m_zoom) / 2, (height() - m_size * m_zoom) / 2);
        update();
    }
protected:
    void resizeEvent(QResizeEvent* event) override {
        if (!m_placed) {
            fit();
            m_placed = true;
        } else if (event->oldSize().isValid())
            m_offset += QPointF(width() - event->oldSize().width(), height() - event->oldSize().height()) / 2;
        QWidget::resizeEvent(event);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), tc("#080d16"));
        const QRectF area(m_offset, QSizeF(m_size, m_size) * m_zoom);
        // Checkerboard shows transparency; squares stay 8 screen pixels at any zoom.
        p.save();
        p.setClipRect(area.intersected(QRectF(rect())));
        p.fillRect(area, tc("#1b2433"));
        p.setPen(Qt::NoPen);
        p.setBrush(tc("#273245"));
        for (double y = area.top(); y < area.bottom(); y += 8)
            for (double x = area.left(); x < area.right(); x += 8)
                if ((int((x - area.left()) / 8) + int((y - area.top()) / 8)) % 2 == 0)
                    p.drawRect(QRectF(x, y, 8, 8));
        p.restore();
        p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.drawImage(area, m_image);
        if (m_zoom >= 8) {
            p.setPen(QPen(QColor(255, 255, 255, 26), 1));
            for (int i = 1; i < m_size; ++i) {
                p.drawLine(QPointF(area.left() + i * m_zoom, area.top()), QPointF(area.left() + i * m_zoom, area.bottom()));
                p.drawLine(QPointF(area.left(), area.top() + i * m_zoom), QPointF(area.right(), area.top() + i * m_zoom));
            }
        }
        if (!m_selection.empty()) {   // tinted pixels with a black / white dashed outline
            QVector<QLineF> edges;
            const auto on = [this](int x, int y) { return inside(QPoint(x, y)) && m_selection[size_t(y) * m_size + x]; };
            for (int y = 0; y < m_size; ++y)
                for (int x = 0; x < m_size; ++x) {
                    if (!on(x, y)) continue;
                    const QRectF cell(area.left() + x * m_zoom, area.top() + y * m_zoom, m_zoom, m_zoom);
                    p.fillRect(cell, QColor(56, 189, 248, 48));
                    if (!on(x, y - 1)) edges << QLineF(cell.topLeft(), cell.topRight());
                    if (!on(x, y + 1)) edges << QLineF(cell.bottomLeft(), cell.bottomRight());
                    if (!on(x - 1, y)) edges << QLineF(cell.topLeft(), cell.bottomLeft());
                    if (!on(x + 1, y)) edges << QLineF(cell.topRight(), cell.bottomRight());
                }
            p.setPen(QPen(QColor(0, 0, 0, 220), 1));
            p.drawLines(edges);
            p.setPen(QPen(Qt::white, 1, Qt::DashLine));
            p.drawLines(edges);
        }
        p.setPen(QPen(tc("#38bdf8"), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(area.adjusted(-0.5, -0.5, 0.5, 0.5));
        if ((m_tool == Tool::Pencil || m_tool == Tool::Eraser || m_tool == Tool::Smudge) && m_hover.x() >= 0) {
            if (m_tool != Tool::Smudge && m_hasLast && (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier)) {  // straight-line preview
                p.setPen(QPen(QColor(255, 255, 255, 150), 1, Qt::DashLine));
                p.drawLine(QPointF(area.left() + (m_lastEnd.x() + 0.5) * m_zoom, area.top() + (m_lastEnd.y() + 0.5) * m_zoom),
                           QPointF(area.left() + (m_hover.x() + 0.5) * m_zoom, area.top() + (m_hover.y() + 0.5) * m_zoom));
            }
            p.setPen(QPen(QColor(255, 255, 255, 200), 1));
            p.drawRect(QRectF(area.left() + (m_hover.x() - brush / 2) * m_zoom, area.top() + (m_hover.y() - brush / 2) * m_zoom,
                              brush * m_zoom, brush * m_zoom));
        }
    }
    void mousePressEvent(QMouseEvent* e) override {
        setFocus();
        syncModifiers();
        m_lastScreen = e->position();
        if (e->button() == Qt::MiddleButton || (e->button() == Qt::LeftButton && m_tool == Tool::Hand)) {
            m_panning = true;
            setCursor(Qt::ClosedHandCursor);
            return;
        }
        if (m_tool == Tool::Zoom) {
            // Dolly: drag left/right to zoom around the press point; a plain click steps 2x in / out.
            m_dolly = true;
            m_dollyMoved = false;
            m_dollyOut = e->button() == Qt::RightButton;
            m_dollyStart = e->position();
            m_dollyZoom = m_zoom;
            m_dollySource = (e->position() - m_offset) / m_zoom;
            return;
        }
        if (e->button() != Qt::LeftButton && e->button() != Qt::RightButton) return;
        const QPoint pixel = pixelAt(e->position());
        if (m_tool == Tool::Picker) {
            if (inside(pixel) && picked) picked(m_image.pixelColor(pixel));
            return;
        }
        if (m_tool == Tool::RectSelect || m_tool == Tool::Wand) {   // Shift adds, Ctrl subtracts, right click deselects
            if (e->button() == Qt::RightButton) { clearSelection(); return; }
            const int mode = e->modifiers().testFlag(Qt::ShiftModifier) ? 1 : e->modifiers().testFlag(Qt::ControlModifier) ? 2 : 0;
            if (m_tool == Tool::Wand) {
                if (inside(pixel)) { combineSelection(matching(pixel), m_selection, mode); update(); }
                else if (mode == 0) clearSelection();
                return;
            }
            m_selecting = true;
            m_selectMoved = false;
            m_selectMode = mode;
            m_selectBase = m_selection;
            m_selectFrom = clamped(pixel);
            if (mode == 0) m_selection.clear();
            update();
            return;
        }
        if (m_tool == Tool::Fill) {   // inside a selection: fill the selection; otherwise the matching area
            if (!inside(pixel) || !selected(pixel)) return;
            pushUndo();
            fillMask(hasSelection() ? m_selection : matching(pixel), e->button() == Qt::RightButton ? QColor(0, 0, 0, 0) : color);
            update();
            if (changed) changed();
            return;
        }
        if (m_tool == Tool::Smudge) {   // the finger picks up the colour under it and drags it along
            if (e->button() != Qt::LeftButton || !inside(pixel)) return;
            pushUndo();
            const QRgb p = m_image.pixel(pixel);
            const double a = qAlpha(p) / 255.0;
            m_carry[0] = qAlpha(p);
            m_carry[1] = qRed(p) * a; m_carry[2] = qGreen(p) * a; m_carry[3] = qBlue(p) * a;
            m_stroking = true;
            m_lastPixel = pixel;
            return;
        }
        pushUndo();
        m_erase = m_tool == Tool::Eraser || e->button() == Qt::RightButton;
        if ((e->modifiers() & Qt::ShiftModifier) && m_hasLast) {  // Shift + click: straight line from the last point
            drawLine(m_lastEnd, pixel);
            m_lastEnd = pixel;
            update();
            if (changed) changed();
            return;
        }
        m_stroking = true;
        m_lastPixel = pixel;
        paintPixel(pixel);
        update();
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        syncModifiers();
        const QPoint pixel = pixelAt(e->position());
        const QPoint hover = inside(pixel) ? pixel : QPoint(-1, -1);
        if (hover != m_hover) {
            m_hover = hover;
            update();
        }
        if (m_dolly) {
            const double dx = e->position().x() - m_dollyStart.x();
            if (std::abs(dx) > 3) m_dollyMoved = true;
            if (m_dollyMoved) {
                m_zoom = std::clamp(m_dollyZoom * std::exp(dx / 150.0), 1.0, 64.0);
                m_offset = m_dollyStart - m_dollySource * m_zoom;
                update();
            }
        } else if (m_panning) {
            m_offset += e->position() - m_lastScreen;
            update();
        } else if (m_selecting) {
            dragRect(pixel);
        } else if (m_stroking) {
            drawLine(m_lastPixel, pixel, m_tool == Tool::Smudge);
            m_lastPixel = pixel;
            update();
        } else if (m_tool == Tool::Picker && (e->buttons() & Qt::LeftButton) && inside(pixel) && picked)
            picked(m_image.pixelColor(pixel));
        m_lastScreen = e->position();
    }
    void mouseReleaseEvent(QMouseEvent*) override {
        const bool wasStroking = m_stroking;
        if (m_dolly && !m_dollyMoved) zoomAt(m_dollyStart, m_dollyOut ? 0.5 : 2.0);
        m_dolly = false;
        if (m_selecting) {   // a click without a drag deselects
            if (!m_selectMoved && m_selectMode == 0) m_selection.clear();
            m_selecting = false;
            update();
        }
        if (wasStroking && m_tool != Tool::Smudge) {
            m_lastEnd = m_lastPixel;
            m_hasLast = true;
        }
        m_stroking = m_panning = false;
        updateCursor();
        if (wasStroking && changed) changed();
    }
    void focusOutEvent(QFocusEvent* e) override {
        holdPicker(false);
        QWidget::focusOutEvent(e);
    }
    void enterEvent(QEnterEvent* e) override {
        syncModifiers();
        QWidget::enterEvent(e);
    }
    void leaveEvent(QEvent*) override {
        m_hover = QPoint(-1, -1);
        update();
    }
    void wheelEvent(QWheelEvent* e) override {
        if (e->modifiers().testFlag(Qt::ControlModifier)) {   // Ctrl + wheel: the active tool's main setting
            const int direction = e->angleDelta().y() > 0 ? 1 : -1;
            const Tool tool = m_altHeld ? m_altPrevious : m_tool;
            if (tool == Tool::Pencil || tool == Tool::Eraser) stepBrush(direction);
            else if (tool == Tool::Smudge) {
                smudgeStrength = std::clamp(smudgeStrength + direction * 5, 10, 100);
                if (strengthChanged) strengthChanged(smudgeStrength);
            }
            e->accept();
            return;
        }
        zoomAt(e->position(), std::pow(1.25, e->angleDelta().y() / 120.0));
        e->accept();
    }
private:
    QPoint pixelAt(QPointF position) const {
        return QPoint(int(std::floor((position.x() - m_offset.x()) / m_zoom)), int(std::floor((position.y() - m_offset.y()) / m_zoom)));
    }
    bool inside(QPoint pixel) const { return pixel.x() >= 0 && pixel.y() >= 0 && pixel.x() < m_size && pixel.y() < m_size; }
    void zoomAt(QPointF anchor, double factor) {
        const double next = std::clamp(m_zoom * factor, 1.0, 64.0);
        const QPointF source = (anchor - m_offset) / m_zoom;
        m_zoom = next;
        m_offset = anchor - source * m_zoom;
        update();
    }
    QPoint clamped(QPoint pixel) const { return QPoint(std::clamp(pixel.x(), 0, m_size - 1), std::clamp(pixel.y(), 0, m_size - 1)); }
    bool selected(QPoint pixel) const { return m_selection.empty() || m_selection[size_t(pixel.y()) * m_size + pixel.x()]; }
    void fillMask(const std::vector<uchar>& mask, const QColor& fill) {
        for (int y = 0; y < m_size; ++y)
            for (int x = 0; x < m_size; ++x)
                if (mask[size_t(y) * m_size + x]) m_image.setPixelColor(x, y, fill);
    }
    // Pixels whose colour (including alpha) is within the tolerance of the seed pixel.
    std::vector<uchar> matching(QPoint seed) const {
        std::vector<uchar> mask(size_t(m_size) * m_size, 0);
        const QRgb ref = m_image.pixel(seed);
        const auto same = [&](QRgb p) {
            if (qAlpha(p) == 0 && qAlpha(ref) == 0) return true;   // transparent is transparent whatever its colour
            return std::max({std::abs(qRed(p) - qRed(ref)), std::abs(qGreen(p) - qGreen(ref)),
                             std::abs(qBlue(p) - qBlue(ref)), std::abs(qAlpha(p) - qAlpha(ref))}) <= tolerance;
        };
        if (!contiguous) {
            for (int y = 0; y < m_size; ++y)
                for (int x = 0; x < m_size; ++x)
                    mask[size_t(y) * m_size + x] = same(m_image.pixel(x, y)) ? 1 : 0;
            return mask;
        }
        std::vector<QPoint> open{seed};
        mask[size_t(seed.y()) * m_size + seed.x()] = 1;
        while (!open.empty()) {
            const QPoint at = open.back();
            open.pop_back();
            for (const QPoint step : {QPoint(1, 0), QPoint(-1, 0), QPoint(0, 1), QPoint(0, -1)}) {
                const QPoint next = at + step;
                if (!inside(next)) continue;
                uchar& flag = mask[size_t(next.y()) * m_size + next.x()];
                if (flag || !same(m_image.pixel(next))) continue;
                flag = 1;
                open.push_back(next);
            }
        }
        return mask;
    }
    // mode 0 replaces the selection with `mask`, 1 adds it to `base`, 2 removes it from `base`.
    void combineSelection(const std::vector<uchar>& mask, std::vector<uchar> base, int mode) {
        if (mode == 0) base = mask;
        else {
            base.resize(mask.size(), 0);
            for (size_t i = 0; i < mask.size(); ++i)
                if (mask[i]) base[i] = mode == 1 ? 1 : 0;
        }
        if (std::none_of(base.begin(), base.end(), [](uchar v) { return v != 0; })) base.clear();
        m_selection = std::move(base);
    }
    void dragRect(QPoint pixel) {
        const QPoint to = clamped(pixel);
        if (to != m_selectFrom) m_selectMoved = true;
        if (!m_selectMoved) return;
        std::vector<uchar> mask(size_t(m_size) * m_size, 0);
        for (int y = std::min(m_selectFrom.y(), to.y()); y <= std::max(m_selectFrom.y(), to.y()); ++y)
            for (int x = std::min(m_selectFrom.x(), to.x()); x <= std::max(m_selectFrom.x(), to.x()); ++x)
                mask[size_t(y) * m_size + x] = 1;
        combineSelection(mask, m_selectBase, m_selectMode);
        update();
    }
    // One finger step: every pixel under the brush becomes `strength` carried colour + the rest its own,
    // then the carried colour drifts towards what it passed over. Alpha is snapped so edges stay crisp.
    void smudgeStep(QPoint center) {
        const double s = std::clamp(smudgeStrength, 10, 100) / 100.0;
        const int first = -(brush / 2);
        double under[4] = {0, 0, 0, 0};
        int count = 0;
        for (int dy = 0; dy < brush; ++dy)
            for (int dx = 0; dx < brush; ++dx) {
                const QPoint pixel(center.x() + first + dx, center.y() + first + dy);
                if (!inside(pixel) || !selected(pixel)) continue;
                const QRgb p = m_image.pixel(pixel);
                const double a = qAlpha(p) / 255.0;
                const double now[4] = {double(qAlpha(p)), qRed(p) * a, qGreen(p) * a, qBlue(p) * a};
                double out[4];
                for (int k = 0; k < 4; ++k) {
                    out[k] = m_carry[k] * s + now[k] * (1 - s);
                    under[k] += now[k];
                }
                ++count;
                if (out[0] < 127.5) { m_image.setPixel(pixel, qRgba(0, 0, 0, 0)); continue; }
                const double alpha = std::max(1.0, out[0]);
                const auto channel = [&](double premultiplied) { return std::clamp(int(premultiplied * 255.0 / alpha + 0.5), 0, 255); };
                m_image.setPixel(pixel, qRgba(channel(out[1]), channel(out[2]), channel(out[3]), 255));
            }
        if (count == 0) return;
        const double drift = std::clamp(smudgeBlend, 0, 100) / 100.0;
        for (int k = 0; k < 4; ++k) m_carry[k] = m_carry[k] * (1 - drift) + under[k] / count * drift;
    }
    void paintPixel(QPoint center) {
        if (m_tool == Tool::Smudge) { smudgeStep(center); return; }
        const int first = -(brush / 2);
        for (int dy = 0; dy < brush; ++dy)
            for (int dx = 0; dx < brush; ++dx) {
                const QPoint pixel(center.x() + first + dx, center.y() + first + dy);
                if (!inside(pixel) || !selected(pixel)) continue;
                m_image.setPixelColor(pixel, m_erase ? QColor(0, 0, 0, 0) : color);
            }
    }
    void drawLine(QPoint from, QPoint to, bool skipFirst = false) {  // Bresenham: no gaps when the pointer moves fast
        int x = from.x(), y = from.y();
        bool first = true;
        const int dx = std::abs(to.x() - x), dy = -std::abs(to.y() - y);
        const int sx = x < to.x() ? 1 : -1, sy = y < to.y() ? 1 : -1;
        int error = dx + dy;
        for (;;) {
            if (!(skipFirst && first)) paintPixel(QPoint(x, y));
            first = false;
            if (x == to.x() && y == to.y()) break;
            const int doubled = 2 * error;
            if (doubled >= dy) { error += dy; x += sx; }
            if (doubled <= dx) { error += dx; y += sy; }
        }
    }
    void pushUndo() {
        m_undo.push_back(m_image);
        if (m_undo.size() > 60) m_undo.erase(m_undo.begin());
        m_redo.clear();
    }
    bool step(std::vector<QImage>& from, std::vector<QImage>& to) {
        if (from.empty()) return false;
        to.push_back(m_image);
        m_image = from.back();
        from.pop_back();
        update();
        if (changed) changed();
        return true;
    }
    void updateCursor() {
        setCursor(m_tool == Tool::Hand ? Qt::OpenHandCursor : m_tool == Tool::Zoom ? Qt::PointingHandCursor : Qt::CrossCursor);
    }
    int m_size;
    QImage m_image;
    std::vector<QImage> m_undo, m_redo;
    Tool m_tool = Tool::Pencil, m_previousTool = Tool::Pencil;
    bool m_held = false;
    double m_zoom = 8;
    QPointF m_offset, m_lastScreen;
    QPoint m_hover{-1, -1}, m_lastPixel;
    bool m_placed = false, m_panning = false, m_stroking = false, m_erase = false;
    bool m_dolly = false, m_dollyMoved = false, m_dollyOut = false, m_hasLast = false;
    QPointF m_dollyStart, m_dollySource;
    double m_dollyZoom = 1;
    QPoint m_lastEnd;
    double m_carry[4] = {0, 0, 0, 0};   // premultiplied a, r, g, b carried by the finger
    bool m_altHeld = false;
    Tool m_altPrevious = Tool::Pencil;
    std::vector<uchar> m_selection, m_selectBase;
    bool m_selecting = false, m_selectMoved = false;
    int m_selectMode = 0;
    QPoint m_selectFrom;

    friend class IconPixelEditor;
};

IconPixelEditor::IconPixelEditor(int size, const QImage& initial, QWidget* parent) : QDialog(parent), m_size(size) {
    setWindowTitle(QString("%1  %2 x %2").arg(I18n::text("Icon Editor")).arg(size));
    resize(980, 840);
    setMinimumSize(880, 720);
    setAcceptDrops(true);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    auto* body = new QWidget(this);
    auto* row = new QHBoxLayout(body);
    m_rowLayout = row;
    row->setContentsMargins(14, 12, 14, 12);
    row->setSpacing(12);

    const QString panelStyle = QString("QFrame#iconPanel{background:%1;border:1px solid %2;border-radius:10px;}")
                                   .arg(tc("#0f1a2a").name(), tc("#263b52").name());
    const QString toolStyle =
        QString("QToolButton{background:%1;border:1px solid %2;border-radius:8px;}"
                "QToolButton:hover{background:%3;}QToolButton:checked{background:%4;border-color:%4;}"
                "QToolButton:disabled{opacity:.4;}")
            .arg(tc("#101e30").name(), tc("#28374d").name(), tc("#172f46").name(), tc("#126391").name(), tc("#38bdf8").name());

    // ---- tools ----
    auto* tools = new QFrame(body);
    tools->setObjectName("iconPanel");
    tools->setStyleSheet(panelStyle + toolStyle);
    auto* toolColumn = new QVBoxLayout(tools);
    toolColumn->setContentsMargins(8, 8, 8, 8);
    toolColumn->setSpacing(4);
    m_canvas = new IconPixelCanvas(size, body);
    auto* group = new QButtonGroup(tools);
    group->setExclusive(true);
    struct Entry { Tool tool; const char* tip; const char* id; };
    for (const Entry& entry : {Entry{Tool::Hand, "Hand", "UI::IconPixelEditor.hand"}, Entry{Tool::Zoom, "Zoom - right click zooms out", "UI::IconPixelEditor.zoom"},
                               Entry{Tool::Pencil, "Pencil - right click erases", "UI::IconPixelEditor.pencil"},
                               Entry{Tool::Picker, "Eyedropper", "UI::IconPixelEditor.picker"}, Entry{Tool::Eraser, "Alpha eraser", "UI::IconPixelEditor.eraser"},
                               Entry{Tool::Smudge, "Finger - drags the neighbouring pixels along the stroke", "UI::IconPixelEditor.smudge"},
                               Entry{Tool::RectSelect, "Rectangular selection", "UI::IconPixelEditor.select"},
                               Entry{Tool::Wand, "Magic wand - selects pixels of a similar color", "UI::IconPixelEditor.wand"},
                               Entry{Tool::Fill, "Fill - an area or the selection", "UI::IconPixelEditor.fill"}}) {
        auto* button = new QToolButton(tools);
        button->setCheckable(true);
        button->setFixedSize(42, 38);
        button->setIcon(toolIcon(entry.tool, tc("#b8d2f0")));
        button->setIconSize(QSize(22, 22));
        button->setToolTip(I18n::text(entry.tip));
        button->setProperty("shortcutCommand", QString::fromLatin1(entry.id));
        button->setProperty("tooltipPlacement", "Top");
        button->setCursor(Qt::PointingHandCursor);
        group->addButton(button);
        m_toolButtons.insert(int(entry.tool), button);
        toolColumn->addWidget(button);
        const Tool tool = entry.tool;
        connect(button, &QToolButton::clicked, this, [this, tool] { m_canvas->setTool(tool); if (m_toolOptions) m_toolOptions(int(tool)); });
        if (tool == Tool::Pencil) button->setChecked(true);
    }
    toolColumn->addSpacing(6);
    const auto actionButton = [&](IconType icon, const char* tip, const char* id, std::function<void()> action) {
        auto* button = new QToolButton(tools);
        button->setFixedSize(42, 32);
        button->setIcon(VectorIcons::get(icon, 20, tc("#b8d2f0").name(), "#ffffff", "#ffffff"));
        button->setIconSize(QSize(20, 20));
        button->setToolTip(I18n::text(tip));
        button->setProperty("shortcutCommand", QString::fromLatin1(id));
        button->setProperty("tooltipPlacement", "Top");
        button->setCursor(Qt::PointingHandCursor);
        toolColumn->addWidget(button);
        connect(button, &QToolButton::clicked, this, [action] { action(); });
    };
    actionButton(IconType::Undo, "Undo", "UI::IconPixelEditor.undo", [this] { m_canvas->undo(); });
    actionButton(IconType::Redo, "Redo", "UI::IconPixelEditor.redo", [this] { m_canvas->redo(); });
    actionButton(IconType::FullscreenBox, "Fit to window", "UI::IconPixelEditor.fit", [this] { m_canvas->fit(); });
    toolColumn->addStretch(1);
    row->addWidget(tools);

    // ---- canvas ----
    auto* canvasFrame = new QFrame(body);
    canvasFrame->setObjectName("iconPanel");
    canvasFrame->setStyleSheet(panelStyle);
    auto* canvasLayout = new QVBoxLayout(canvasFrame);
    canvasLayout->setContentsMargins(2, 2, 2, 2);
    canvasLayout->addWidget(m_canvas);
    row->addWidget(canvasFrame, 1);

    // ---- colour, palette, load, preview ----
    auto* side = new QFrame(body);
    side->setObjectName("iconPanel");
    side->setStyleSheet(panelStyle);
    side->setFixedWidth(292);
    auto* sideColumn = new QVBoxLayout(side);
    sideColumn->setContentsMargins(12, 12, 12, 12);
    sideColumn->setSpacing(8);

    const auto caption = [&](const QString& text) {
        auto* label = new QLabel(I18n::text(text), side);
        label->setStyleSheet(QString("color:%1;font-weight:700;font-size:11px;").arg(tc("#7f93ad").name()));
        return label;
    };
    sideColumn->addWidget(caption("COLOR"));
    auto* colorRow = new QHBoxLayout;
    m_swatch = new QPushButton(side);
    m_swatch->setFixedSize(44, 32);
    m_swatch->setCursor(Qt::PointingHandCursor);
    m_swatch->setToolTip(I18n::text("Choose color"));
    m_hex = new QLineEdit(side);
    m_hex->setMaxLength(9);
    colorRow->addWidget(m_swatch);
    colorRow->addWidget(m_hex, 1);
    sideColumn->addLayout(colorRow);
    auto* alphaRow = new QHBoxLayout;
    alphaRow->addWidget(new QLabel(I18n::text("Alpha"), side));
    m_alpha = new QSlider(Qt::Horizontal, side);
    m_alpha->setRange(0, 255);
    m_alpha->setValue(255);
    alphaRow->addWidget(m_alpha, 1);
    sideColumn->addLayout(alphaRow);
    sideColumn->addWidget(caption("PALETTE"));
    auto* palette = new QGridLayout;
    palette->setSpacing(4);
    const char* colors[] = {"#000000", "#3f3f46", "#71717a", "#a1a1aa", "#d4d4d8", "#f4f4f5", "#ffffff", "#7f1d1d",
                            "#dc2626", "#f97316", "#facc15", "#a3e635", "#22c55e", "#10b981", "#06b6d4", "#38bdf8",
                            "#2563eb", "#4f46e5", "#7c3aed", "#c026d3", "#ec4899", "#fb7185", "#78350f", "#92400e",
                            "#fcd9b6", "#f5b78e", "#0f766e", "#1e3a8a", "#581c87", "#831843", "#064e3b", "#1c1917"};
    for (int i = 0; i < 32; ++i) {
        auto* chip = new QPushButton(side);
        chip->setFixedSize(24, 24);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setStyleSheet(QString("QPushButton{background:%1;border:1px solid %2;border-radius:5px;padding:0;}"
                                    "QPushButton:hover{border-color:%3;}")
                                .arg(colors[i], tc("#28374d").name(), tc("#38bdf8").name()));
        palette->addWidget(chip, i / 8, i % 8);
        const QColor color(colors[i]);
        connect(chip, &QPushButton::clicked, this, [this, color] { setColor(color); });
    }
    sideColumn->addLayout(palette);

    auto* load = new QPushButton(I18n::text("Load image..."), side);
    load->setCursor(Qt::PointingHandCursor);
    load->setProperty("keepIcon", true);
    load->setIcon(VectorIcons::get(IconType::Folder, 19, "#b8d2f0", "#ffffff", "#e3f4ff"));
    load->setMinimumHeight(38);
    sideColumn->addWidget(load);
    auto* hint = new QLabel(I18n::text("or drop a picture on this window: it is converted to this size"), side);
    hint->setWordWrap(true);
    hint->setStyleSheet(QString("color:%1;font-size:11px;").arg(tc("#7f93ad").name()));
    sideColumn->addWidget(hint);
    m_status = new QLabel(side);
    m_status->setWordWrap(true);
    m_status->setStyleSheet(QString("color:%1;font-size:11px;").arg(tc("#f87171").name()));
    sideColumn->addWidget(m_status);

    sideColumn->addWidget(caption("PREVIEW"));
    // 256 x 256 box: the largest icon fits exactly, every other size shows at 100 %.
    m_preview = new QLabel(side);
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setFixedSize(256, 256);
    sideColumn->addWidget(m_preview, 0, Qt::AlignHCenter);
    auto* finalLabel = new QLabel(QString("%1 x %1 px - %2").arg(size).arg(I18n::text("final size")), side);
    finalLabel->setStyleSheet(QString("color:%1;font-size:11px;").arg(tc("#7f93ad").name()));
    sideColumn->addWidget(finalLabel);
    sideColumn->addStretch(1);
    row->addWidget(side);

    // ---- tool options bar: shows only the settings of the selected tool ----
    auto* optionsBar = new QFrame(this);
    optionsBar->setObjectName("iconPanel");
    optionsBar->setStyleSheet(panelStyle);
    auto* optionsRow = new QHBoxLayout(optionsBar);
    optionsRow->setContentsMargins(12, 6, 12, 6);
    optionsRow->setSpacing(10);
    auto* optionsOuter = new QHBoxLayout;
    optionsOuter->setContentsMargins(14, 12, 14, 0);
    optionsOuter->addWidget(optionsBar);
    root->addLayout(optionsOuter);
    optionsBar->setFixedHeight(46);
    const QString mutedStyle = QString("color:%1;font-size:11px;").arg(tc("#7f93ad").name());
    const auto makeGroup = [&](QWidget*& out) {
        out = new QWidget(optionsBar);
        auto* layout = new QHBoxLayout(out);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(8);
        optionsRow->addWidget(out);
        return layout;
    };
    const auto sliderGroup = [&](QWidget*& out, const QString& title, const QString& tip, int min, int max, int value, std::function<void(int)> apply) {
        auto* layout = makeGroup(out);
        layout->addWidget(new QLabel(I18n::text(title), out));
        auto* slider = new QSlider(Qt::Horizontal, out);
        slider->setRange(min, max);
        slider->setValue(value);
        slider->setFixedWidth(140);
        slider->setToolTip(I18n::text(tip));
        auto* label = new QLabel(QString::number(value) + " %", out);
        label->setFixedWidth(40);
        layout->addWidget(slider);
        layout->addWidget(label);
        connect(slider, &QSlider::valueChanged, this, [label, apply](int v) { label->setText(QString::number(v) + " %"); apply(v); });
    };
    QWidget *brushGroup = nullptr, *strengthGroup = nullptr, *blendGroup = nullptr;
    {
        auto* layout = makeGroup(brushGroup);
        layout->addWidget(new QLabel(I18n::text("Brush size"), brushGroup));
        auto* brush = new QSpinBox(brushGroup);
        brush->setRange(1, std::max(1, size / 4));
        brush->setButtonSymbols(QAbstractSpinBox::NoButtons);
        brush->setAlignment(Qt::AlignCenter);
        brush->setFixedWidth(52);
        const auto arrow = [&](Qt::ArrowType type, int delta) {
            auto* button = new QToolButton(brushGroup);
            QPixmap chevron(20, 20);   // small chevron, drawn at 2x for a crisp line
            chevron.setDevicePixelRatio(2.0);
            chevron.fill(Qt::transparent);
            {
                QPainter p(&chevron);
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(QPen(tc("#b8d2f0"), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                const bool left = type == Qt::LeftArrow;
                p.drawPolyline(QPolygonF() << QPointF(left ? 6.5 : 3.5, 2.5) << QPointF(left ? 3.5 : 6.5, 5) << QPointF(left ? 6.5 : 3.5, 7.5));
            }
            button->setIcon(QIcon(chevron));
            button->setIconSize(QSize(10, 10));
            button->setAutoRepeat(true);
            button->setFixedSize(24, 24);
            button->setStyleSheet(QString("QToolButton{background:transparent;border:1px solid transparent;border-radius:6px;}"
                                          "QToolButton:hover{background:%1;border-color:%2;}QToolButton:pressed{background:%3;}")
                                      .arg(tc("#172f46").name(), tc("#28374d").name(), tc("#126391").name()));
            button->setCursor(Qt::PointingHandCursor);
            connect(button, &QToolButton::clicked, brush, [brush, delta] { brush->setValue(brush->value() + delta); });
            return button;
        };
        layout->addWidget(arrow(Qt::LeftArrow, -1));
        layout->addWidget(brush);
        layout->addWidget(arrow(Qt::RightArrow, 1));
        connect(brush, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) { m_canvas->brush = value; });
        m_canvas->brushChanged = [brush](int value) { brush->setValue(value); };
    }
    sliderGroup(strengthGroup, "Finger strength", "How much of the dragged color stays in each pixel the finger passes", 10, 100,
                m_canvas->smudgeStrength, [this](int v) { m_canvas->smudgeStrength = v; });
    if (auto* strengthSlider = strengthGroup->findChild<QSlider*>())
        m_canvas->strengthChanged = [strengthSlider](int value) { strengthSlider->setValue(value); };
    sliderGroup(blendGroup, "Blending", "How quickly the dragged color mixes with the pixels it passes over (0 = never, the streak keeps its color)", 0, 100,
                m_canvas->smudgeBlend, [this](int v) { m_canvas->smudgeBlend = v; });
    QWidget *toleranceGroup = nullptr, *contiguousGroup = nullptr, *selectionGroup = nullptr;
    {
        auto* layout = makeGroup(toleranceGroup);
        layout->addWidget(new QLabel(I18n::text("Tolerance"), toleranceGroup));
        auto* slider = new QSlider(Qt::Horizontal, toleranceGroup);
        slider->setRange(0, 255);
        slider->setValue(m_canvas->tolerance);
        slider->setFixedWidth(140);
        slider->setToolTip(I18n::text("How different a color may be from the clicked one (0 = exactly the same)"));
        auto* value = new QLabel(QString::number(m_canvas->tolerance), toleranceGroup);
        value->setFixedWidth(28);
        layout->addWidget(slider);
        layout->addWidget(value);
        connect(slider, &QSlider::valueChanged, this, [this, value](int v) { m_canvas->tolerance = v; value->setText(QString::number(v)); });
    }
    {
        auto* layout = makeGroup(contiguousGroup);
        auto* box = new QCheckBox(I18n::text("Contiguous"), contiguousGroup);
        box->setChecked(m_canvas->contiguous);
        box->setCursor(Qt::PointingHandCursor);
        box->setToolTip(I18n::text("On: only the connected area. Off: every pixel of a similar color."));
        layout->addWidget(box);
        connect(box, &QCheckBox::toggled, this, [this](bool on) { m_canvas->contiguous = on; });
    }
    {
        auto* layout = makeGroup(selectionGroup);
        const auto command = [&](const QString& title, const QString& tip, std::function<void()> action) {
            auto* button = new QPushButton(I18n::text(title), selectionGroup);
            button->setAutoDefault(false);
            button->setCursor(Qt::PointingHandCursor);
            button->setToolTip(I18n::text(tip));
            button->setFixedHeight(28);
            layout->addWidget(button);
            connect(button, &QPushButton::clicked, this, [action] { action(); });
        };
        command("Fill selection", "Fills the selected pixels with the current color", [this] { m_canvas->fillSelection(m_color); });
        command("Clear pixels", "Makes the selected pixels transparent (Delete)", [this] { m_canvas->fillSelection(QColor(0, 0, 0, 0)); });
        command("Deselect", "Removes the selection (Ctrl+D or Esc)", [this] { m_canvas->clearSelection(); });
    }
    auto* toolHint = new QLabel(optionsBar);
    toolHint->setStyleSheet(mutedStyle);
    toolHint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred); // a long hint never widens the window
    optionsRow->addWidget(toolHint, 1);
    m_toolOptions = [=](int toolId) {
        const Tool tool = Tool(toolId);
        brushGroup->setVisible(tool == Tool::Pencil || tool == Tool::Eraser || tool == Tool::Smudge);
        strengthGroup->setVisible(tool == Tool::Smudge);
        blendGroup->setVisible(tool == Tool::Smudge);
        toleranceGroup->setVisible(tool == Tool::Wand || tool == Tool::Fill);
        contiguousGroup->setVisible(tool == Tool::Wand || tool == Tool::Fill);
        selectionGroup->setVisible(tool == Tool::RectSelect || tool == Tool::Wand);
        const char* text = tool == Tool::Hand ? "Drag to pan the picture. Space also holds the hand."
                         : tool == Tool::Zoom ? "Click to zoom in, right click to zoom out, drag left/right to zoom smoothly."
                         : tool == Tool::Picker ? "Click a pixel to take its color. Alt switches to this tool while held."
                         : tool == Tool::Pencil ? "Right click erases, Shift + click draws a straight line, Ctrl + wheel changes the brush size."
                         : tool == Tool::Eraser ? "Makes pixels transparent."
                         : tool == Tool::RectSelect ? "Drag to select. Shift adds, Ctrl subtracts."
                         : tool == Tool::Wand ? "Shift adds, Ctrl subtracts."
                         : tool == Tool::Fill ? "Click fills the area or the selection, right click makes it transparent."
                                                : "Drag to pull the neighbouring pixels along the stroke. Ctrl + wheel changes the strength.";
        toolHint->setText(I18n::text(text));
    };
    m_toolOptions(int(Tool::Pencil));
    root->addWidget(body, 1);
    auto* footer = new QHBoxLayout;
    footer->setContentsMargins(14, 0, 14, 12);
    auto* cancel = new QPushButton(I18n::text("Cancel"), this);
    auto* apply = new QPushButton(I18n::text("Apply"), this);
    footer->addStretch(1);
    footer->addWidget(cancel);
    footer->addWidget(apply);
    root->addLayout(footer);
    installDialogChrome(this, root);
    Design::applyDialog(this);

    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(apply, &QPushButton::clicked, this, &QDialog::accept);
    connect(load, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(this, I18n::text("Load image..."), {},
                                                          "Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.tif *.tiff *.ico);;All files (*.*)");
        if (!file.isEmpty()) loadFile(file);
    });
    connect(m_swatch, &QPushButton::clicked, this, [this] {
        const QColor chosen = QColorDialog::getColor(m_color, this, I18n::text("Choose color"), QColorDialog::ShowAlphaChannel);
        if (chosen.isValid()) setColor(chosen);
    });
    connect(m_hex, &QLineEdit::editingFinished, this, [this] {
        const QColor typed(m_hex->text().trimmed());
        if (typed.isValid()) setColor(QColor(typed.red(), typed.green(), typed.blue(), m_alpha->value()));
        else setColor(m_color);
    });
    connect(m_alpha, &QSlider::valueChanged, this, [this](int value) {
        QColor next = m_color;
        next.setAlpha(value);
        setColor(next);
    });
    m_canvas->picked = [this](const QColor& color) { setColor(color); };
    m_canvas->changed = [this] { refreshPreview(); };
    if (!initial.isNull()) m_canvas->setImage(initial.size() == QSize(size, size) ? initial : Core::Icon::renderSize(initial, size, true), false);
    // ---- remembered settings (shared by every icon size and every editor session) ----
    {
        QSettings settings("PromptModifier2", "PromptModifierApp");
        settings.beginGroup("iconEditor");
        if (const QColor saved(settings.value("color").toString()); saved.isValid()) m_color = saved;
        if (m_canvas->brushChanged) m_canvas->brushChanged(settings.value("brush", 1).toInt());
        if (m_canvas->strengthChanged) m_canvas->strengthChanged(std::clamp(settings.value("fingerStrength", m_canvas->smudgeStrength).toInt(), 10, 100));
        if (auto* slider = blendGroup->findChild<QSlider*>()) slider->setValue(std::clamp(settings.value("fingerBlend", m_canvas->smudgeBlend).toInt(), 0, 100));
        if (auto* slider = toleranceGroup->findChild<QSlider*>()) slider->setValue(std::clamp(settings.value("tolerance", m_canvas->tolerance).toInt(), 0, 255));
        if (auto* box = contiguousGroup->findChild<QCheckBox*>()) box->setChecked(settings.value("contiguous", true).toBool());
        const int toolId = settings.value("tool", int(Tool::Pencil)).toInt();
        if (auto* button = m_toolButtons.value(toolId)) button->click();
        if (settings.value("maximized", false).toBool()) setWindowState(windowState() | Qt::WindowMaximized);
    }
    setColor(m_color);
    refreshPreview();
}

IconPixelEditor::~IconPixelEditor() {
    QSettings settings("PromptModifier2", "PromptModifierApp");
    settings.beginGroup("iconEditor");
    settings.setValue("color", m_color.name(QColor::HexArgb));
    settings.setValue("brush", m_canvas->brush);
    settings.setValue("fingerStrength", m_canvas->smudgeStrength);
    settings.setValue("fingerBlend", m_canvas->smudgeBlend);
    settings.setValue("tolerance", m_canvas->tolerance);
    settings.setValue("contiguous", m_canvas->contiguous);
    settings.setValue("tool", int(m_canvas->m_altHeld ? m_canvas->m_altPrevious : m_canvas->m_tool));
    settings.setValue("maximized", isMaximized() || property("manualMaximize").toBool());
}

QImage IconPixelEditor::result() const { return m_canvas->image(); }

void IconPixelEditor::setConversion(const QImage& source, const Core::Icon::ReduceOptions& options) {
    if (source.isNull() || m_size > 128 || m_convPanel) return;
    m_source = source;
    m_options = options;
    const QString panelStyle = QString("QFrame#iconPanel{background:%1;border:1px solid %2;border-radius:10px;}")
                                   .arg(tc("#0f1a2a").name(), tc("#263b52").name());
    const QString muted = QString("color:%1;font-size:11px;").arg(tc("#7f93ad").name());
    // Two stacked panels: CONVERSION (smart resizer, on/off per size) and TRANSPARENCY (threshold, independent of it).
    m_convPanel = new QFrame(this);
    m_convPanel->setFixedWidth(236);
    auto* stack = new QVBoxLayout(m_convPanel);
    stack->setContentsMargins(0, 0, 0, 0);
    stack->setSpacing(10);
    const auto makeFrame = [&]() {
        auto* frame = new QFrame(m_convPanel);
        frame->setObjectName("iconPanel");
        frame->setStyleSheet(panelStyle);
        auto* layout = new QVBoxLayout(frame);
        layout->setContentsMargins(12, 12, 12, 12);
        layout->setSpacing(8);
        stack->addWidget(frame);
        return layout;
    };
    const auto caption = [&](const QString& text, QWidget* parent) {
        auto* label = new QLabel(I18n::text(text), parent);
        label->setStyleSheet(QString("color:%1;font-weight:700;font-size:11px;").arg(tc("#7f93ad").name()));
        return label;
    };
    const auto addSlider = [&](QVBoxLayout* into, QWidget* parent, const QString& title, int min, int max, QSlider*& out, QLabel*& value, const QString& tip) {
        auto* head = new QHBoxLayout;
        head->addWidget(new QLabel(I18n::text(title), parent));
        value = new QLabel(parent);
        value->setStyleSheet(muted);
        head->addStretch(1);
        head->addWidget(value);
        into->addLayout(head);
        out = new QSlider(Qt::Horizontal, parent);
        out->setRange(min, max);
        out->setToolTip(I18n::text(tip));
        into->addWidget(out);
    };

    // ---- CONVERSION ----
    auto* column = makeFrame();
    auto* convFrame = qobject_cast<QWidget*>(column->parentWidget());
    column->addWidget(caption("CONVERSION", convFrame));
    m_smartCheck = new QCheckBox(I18n::text("Smart conversion"), convFrame);
    m_smartCheck->setCursor(Qt::PointingHandCursor);
    m_smartCheck->setToolTip(I18n::text("Off: this size is resized the plain smooth way. The setting is per size."));
    column->addWidget(m_smartCheck);
    m_convBody = new QWidget(convFrame);
    auto* body = new QVBoxLayout(m_convBody);
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(8);
    column->addWidget(m_convBody);

    // Source picture: click it to pick the icon's main colour from the original pixels.
    auto* view = new SourceLabel(m_convBody);
    m_sourceView = view;
    view->setFixedSize(210, 210);
    view->setAlignment(Qt::AlignCenter);
    view->setCursor(Qt::CrossCursor);
    view->setToolTip(I18n::text("Click the picture to pick the main color"));
    QPixmap shownPixmap(view->size());
    shownPixmap.fill(tc("#141d2d"));
    {
        const QImage scaled = m_source.scaled(view->size() - QSize(4, 4), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QPainter p(&shownPixmap);
        p.setPen(Qt::NoPen);
        p.setBrush(tc("#1f2b3e"));
        for (int y = 0; y < shownPixmap.height(); y += 8)
            for (int x = 0; x < shownPixmap.width(); x += 8)
                if (((x + y) / 8) % 2 == 0) p.drawRect(x, y, 8, 8);
        const QPoint at((shownPixmap.width() - scaled.width()) / 2, (shownPixmap.height() - scaled.height()) / 2);
        p.drawImage(at, scaled);
        view->shown = QRectF(at, QSizeF(scaled.size()));
    }
    view->setPixmap(shownPixmap);
    view->clicked = [this](QPointF at) {
        const QPoint pixel(std::clamp(int(at.x() * m_source.width()), 0, m_source.width() - 1),
                           std::clamp(int(at.y() * m_source.height()), 0, m_source.height() - 1));
        const QColor picked = m_source.pixelColor(pixel);
        if (picked.alpha() < 128) return;
        m_options.mainColor = QColor(picked.red(), picked.green(), picked.blue());
        syncConversionControls();
        reconvert();
    };
    body->addWidget(view, 0, Qt::AlignHCenter);

    body->addWidget(new QLabel(I18n::text("Main color"), m_convBody));
    auto* colorRow = new QHBoxLayout;
    m_mainSwatch = new QPushButton(m_convBody);
    m_mainSwatch->setFixedHeight(28);
    m_mainSwatch->setCursor(Qt::PointingHandCursor);
    m_mainSwatch->setToolTip(I18n::text("Choose color"));
    auto* clear = new QPushButton(I18n::text("None"), m_convBody);
    clear->setCursor(Qt::PointingHandCursor);
    colorRow->addWidget(m_mainSwatch, 1);
    colorRow->addWidget(clear);
    body->addLayout(colorRow);
    connect(m_mainSwatch, &QPushButton::clicked, this, [this] {
        const QColor chosen = QColorDialog::getColor(m_options.mainColor.isValid() ? m_options.mainColor : QColor(0, 200, 255), this, I18n::text("Choose color"));
        if (!chosen.isValid()) return;
        m_options.mainColor = chosen;
        syncConversionControls();
        reconvert();
    });
    connect(clear, &QPushButton::clicked, this, [this] {
        m_options.mainColor = QColor();
        syncConversionControls();
        reconvert();
    });
    addSlider(body, m_convBody, "Main color priority", 0, 100, m_prioritySlider, m_priorityValue, "How strongly pixels take the main color when a block holds several colors");
    addSlider(body, m_convBody, "Smoothing", 0, 3, m_smoothSlider, m_smoothValue, "Removes bumps, dents and stray pixels on flat areas");
    auto* note = new QLabel(I18n::text("Applies to every generated size up to 128 px when you press Apply. Re-converting replaces pencil edits of this size (Ctrl+Z restores them)."), convFrame);
    note->setWordWrap(true);
    note->setStyleSheet(muted);
    column->addWidget(note);

    // ---- TRANSPARENCY (works with or without the smart conversion) ----
    auto* alpha = makeFrame();
    auto* alphaFrame = alpha->parentWidget();
    alpha->addWidget(caption("TRANSPARENCY", alphaFrame));
    m_alphaCheck = new QCheckBox(I18n::text("Cut transparency"), alphaFrame);
    m_alphaCheck->setCursor(Qt::PointingHandCursor);
    m_alphaCheck->setToolTip(I18n::text("Makes every pixel fully opaque or fully transparent, so edges have no semi-transparent fringe. The setting is per size."));
    alpha->addWidget(m_alphaCheck);
    addSlider(alpha, alphaFrame, "Threshold", 1, 100, m_thresholdSlider, m_thresholdValue, "Pixels that are at least this opaque become fully opaque, the rest fully transparent");
    stack->addStretch(1);

    const auto changed = [this] {
        m_options.priority = m_prioritySlider->value();
        m_options.threshold = m_thresholdSlider->value();
        m_options.smoothing = m_smoothSlider->value();
        syncConversionControls();
        reconvert();
    };
    connect(m_prioritySlider, &QSlider::valueChanged, this, changed);
    connect(m_thresholdSlider, &QSlider::valueChanged, this, changed);
    connect(m_smoothSlider, &QSlider::valueChanged, this, changed);
    connect(m_smartCheck, &QCheckBox::toggled, this, [this](bool on) { m_options.smart = on; syncConversionControls(); reconvert(); });
    connect(m_alphaCheck, &QCheckBox::toggled, this, [this](bool on) { m_options.alphaCut = on; syncConversionControls(); reconvert(); });

    m_rowLayout->addWidget(m_convPanel);
    resize(width() + 248, height());
    syncConversionControls();
}

void IconPixelEditor::syncConversionControls() {
    if (!m_convPanel) return;
    QPixmap swatch(110, 22);
    swatch.fill(m_options.mainColor.isValid() ? m_options.mainColor : tc("#1b2433"));
    {
        QPainter p(&swatch);
        p.setPen(QPen(tc("#38bdf8"), 1));
        p.drawRect(swatch.rect().adjusted(0, 0, -1, -1));
        if (!m_options.mainColor.isValid()) p.drawText(swatch.rect(), Qt::AlignCenter, I18n::text("auto"));
    }
    m_mainSwatch->setIcon(QIcon(swatch));
    m_mainSwatch->setIconSize(swatch.size());
    m_mainSwatch->setStyleSheet("QPushButton{padding:0;border:0;background:transparent;}");
    const QList<QWidget*> blocked{m_prioritySlider, m_thresholdSlider, m_smoothSlider, m_smartCheck, m_alphaCheck};
    for (QWidget* w : blocked) w->blockSignals(true);
    m_prioritySlider->setValue(m_options.priority);
    m_thresholdSlider->setValue(m_options.threshold);
    m_smoothSlider->setValue(m_options.smoothing);
    m_smartCheck->setChecked(m_options.smart);
    m_alphaCheck->setChecked(m_options.alphaCut);
    for (QWidget* w : blocked) w->blockSignals(false);
    m_convBody->setEnabled(m_options.smart);
    m_prioritySlider->setEnabled(m_options.mainColor.isValid());
    m_thresholdSlider->setEnabled(m_options.alphaCut);
    m_priorityValue->setText(m_options.mainColor.isValid() ? QString::number(m_options.priority) : QString("-"));
    m_thresholdValue->setText(m_options.alphaCut ? QString::number(m_options.threshold) + " %" : I18n::text("off"));
    m_smoothValue->setText(m_options.smoothing == 0 ? I18n::text("off") : QString::number(m_options.smoothing));
}
void IconPixelEditor::reconvert() {
    if (m_source.isNull()) return;
    m_canvas->setImage(Core::Icon::renderSize(m_source, m_size, true, m_options), true);
}

void IconPixelEditor::setColor(const QColor& color) {
    m_color = color;
    m_canvas->color = color;
    QPixmap swatch(44, 32);
    swatch.fill(tc("#1b2433"));
    {
        QPainter p(&swatch);
        p.fillRect(swatch.rect(), color);
        p.setPen(QPen(tc("#38bdf8"), 1));
        p.drawRect(swatch.rect().adjusted(0, 0, -1, -1));
    }
    m_swatch->setIcon(QIcon(swatch));
    m_swatch->setIconSize(swatch.size());
    m_swatch->setStyleSheet("QPushButton{padding:0;border:0;background:transparent;}");
    m_hex->setText(color.name(QColor::HexRgb));
    m_alpha->blockSignals(true);
    m_alpha->setValue(color.alpha());
    m_alpha->blockSignals(false);
}

void IconPixelEditor::refreshPreview() {
    QPixmap pixmap(m_preview->size());
    pixmap.fill(tc("#1b2433"));
    QPainter p(&pixmap);
    p.setPen(Qt::NoPen);
    p.setBrush(tc("#273245"));
    for (int y = 0; y < pixmap.height(); y += 8)
        for (int x = 0; x < pixmap.width(); x += 8)
            if (((x + y) / 8) % 2 == 0)
                p.drawRect(x, y, 8, 8);
    p.drawImage((pixmap.width() - m_size) / 2, (pixmap.height() - m_size) / 2, m_canvas->image());
    p.setPen(QPen(tc("#28374d"), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(pixmap.rect().adjusted(0, 0, -1, -1));
    m_preview->setPixmap(pixmap);
}

void IconPixelEditor::loadFile(const QString& path) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QImage source = reader.read();
    if (source.isNull()) {
        m_status->setText(I18n::text("Cannot read this image"));
        return;
    }
    m_status->clear();
    m_canvas->setImage(Core::Icon::renderSize(source, m_size, true, m_options), true);
}

void IconPixelEditor::showEvent(QShowEvent* event) {
    QDialog::showEvent(event);
    m_canvas->setFocus();
}

void IconPixelEditor::keyPressEvent(QKeyEvent* event) {
    auto& registry = ShortcutRegistry::instance();
    const auto is = [&](const char* id) { return registry.matches(QString::fromLatin1(id), event); };
    const auto pick = [this](Tool tool) { if (auto* button = m_toolButtons.value(int(tool))) button->click(); };
    if (event->key() == Qt::Key_Alt) m_canvas->syncModifiers();
    else if (is("UI::IconPixelEditor.smudge")) pick(Tool::Smudge);
    else if (event->key() == Qt::Key_Escape && m_canvas->hasSelection()) m_canvas->clearSelection(); // Esc deselects before it closes
    else if (is("UI::IconPixelEditor.select")) pick(Tool::RectSelect);
    else if (is("UI::IconPixelEditor.wand")) pick(Tool::Wand);
    else if (is("UI::IconPixelEditor.fill")) pick(Tool::Fill);
    else if (is("UI::IconPixelEditor.select_all")) m_canvas->selectAll();
    else if (is("UI::IconPixelEditor.deselect")) m_canvas->clearSelection();
    else if (is("UI::IconPixelEditor.delete_selection") && m_canvas->hasSelection()) m_canvas->fillSelection(QColor(0, 0, 0, 0));
    else if (is("UI::IconPixelEditor.hold_hand")) { if (!event->isAutoRepeat()) m_canvas->holdHand(true); }
    else if (is("UI::IconPixelEditor.hand")) pick(Tool::Hand);
    else if (is("UI::IconPixelEditor.zoom")) pick(Tool::Zoom);
    else if (is("UI::IconPixelEditor.pencil")) pick(Tool::Pencil);
    else if (is("UI::IconPixelEditor.picker")) pick(Tool::Picker);
    else if (is("UI::IconPixelEditor.eraser")) pick(Tool::Eraser);
    else if (is("UI::IconPixelEditor.fit")) m_canvas->fit();
    else if (is("UI::IconPixelEditor.undo")) m_canvas->undo();
    else if (is("UI::IconPixelEditor.redo")) m_canvas->redo();
    else if (is("UI::IconPixelEditor.brush_smaller")) m_canvas->stepBrush(-1);
    else if (is("UI::IconPixelEditor.brush_larger")) m_canvas->stepBrush(1);
    else { QDialog::keyPressEvent(event); return; }
    event->accept();
}

void IconPixelEditor::keyReleaseEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Alt) m_canvas->syncModifiers();
    if (!event->isAutoRepeat() && ShortcutRegistry::instance().matches("UI::IconPixelEditor.hold_hand", event)) m_canvas->holdHand(false);
    QDialog::keyReleaseEvent(event);
}

void IconPixelEditor::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) event->acceptProposedAction();
}

void IconPixelEditor::dropEvent(QDropEvent* event) {
    for (const QUrl& url : event->mimeData()->urls())
        if (url.isLocalFile() && QImageReader(url.toLocalFile()).canRead()) {
            loadFile(url.toLocalFile());
            event->acceptProposedAction();
            return;
        }
}
}
