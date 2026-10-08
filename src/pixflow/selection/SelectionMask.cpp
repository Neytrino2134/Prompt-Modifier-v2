#include "SelectionMask.h"
#include <QPainter>
#include <algorithm>
#include <cmath>

namespace QuickCanvas {

SelectionMask::SelectionMask() {}

SelectionMask::SelectionMask(const QSize& size) {
    resize(size);
}

SelectionMask::SelectionMask(int width, int height) {
    resize(QSize(width, height));
}

bool SelectionMask::isEmpty() const {
    if (m_mask.isNull()) return true;
    for (int y = 0; y < m_mask.height(); ++y) {
        const uchar* line = m_mask.constScanLine(y);
        for (int x = 0; x < m_mask.width(); ++x) {
            if (line[x] > 0) return false;
        }
    }
    return true;
}

void SelectionMask::resize(const QSize& size) {
    if (size.width() <= 0 || size.height() <= 0) {
        m_mask = QImage();
        return;
    }
    if (m_mask.size() != size) {
        m_mask = QImage(size, QImage::Format_Grayscale8);
        m_mask.fill(0);
    }
}

uint8_t SelectionMask::getAlpha(int x, int y) const {
    if (m_mask.isNull() || !m_mask.rect().contains(x, y)) return 0;
    return m_mask.constScanLine(y)[x];
}

void SelectionMask::setAlpha(int x, int y, uint8_t alpha) {
    if (!m_mask.isNull() && m_mask.rect().contains(x, y)) {
        m_mask.scanLine(y)[x] = alpha;
    }
}

bool SelectionMask::contains(const QPointF& pt) const {
    if (m_mask.isNull()) return false;
    int x = static_cast<int>(std::floor(pt.x()));
    int y = static_cast<int>(std::floor(pt.y()));
    return getAlpha(x, y) > 127;
}

void SelectionMask::translate(int dx, int dy) {
    if (m_mask.isNull() || (dx == 0 && dy == 0)) return;
    QImage newMask(m_mask.size(), m_mask.format());
    newMask.fill(0);
    QPainter p(&newMask);
    p.drawImage(dx, dy, m_mask);
    p.end();
    m_mask = newMask;
}

SelectionMask SelectionMask::translated(int dx, int dy) const {
    SelectionMask copy = *this;
    copy.translate(dx, dy);
    return copy;
}

void SelectionMask::applyBooleanOp(const QImage& incoming, SelectionMode mode) {
    if (m_mask.isNull()) {
        m_mask = QImage(incoming.size(), QImage::Format_Grayscale8);
        m_mask.fill(0);
    }

    if (mode == SelectionMode::New) {
        m_mask = incoming;
        return;
    }

    int w = std::min(m_mask.width(), incoming.width());
    int h = std::min(m_mask.height(), incoming.height());

    for (int y = 0; y < h; ++y) {
        uchar* dst = m_mask.scanLine(y);
        const uchar* src = incoming.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            if (mode == SelectionMode::Add) {
                dst[x] = static_cast<uchar>(std::min(255, dst[x] + src[x]));
            } else if (mode == SelectionMode::Subtract) {
                dst[x] = static_cast<uchar>(std::max(0, dst[x] - src[x]));
            } else if (mode == SelectionMode::Intersect) {
                dst[x] = static_cast<uchar>((dst[x] * src[x]) / 255);
            }
        }
    }
}

void SelectionMask::selectRect(const QRect& rect, SelectionMode mode) {
    if (m_mask.isNull()) return;
    QImage incoming(m_mask.size(), QImage::Format_Grayscale8);
    incoming.fill(0);

    QPainter painter(&incoming);
    painter.fillRect(rect.intersected(incoming.rect()), Qt::white);
    painter.end();

    applyBooleanOp(incoming, mode);
}

void SelectionMask::selectEllipse(const QRect& rect, SelectionMode mode) {
    if (m_mask.isNull()) return;
    QImage incoming(m_mask.size(), QImage::Format_Grayscale8);
    incoming.fill(0);

    QPainter painter(&incoming);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setBrush(Qt::white);
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(rect);
    painter.end();

    applyBooleanOp(incoming, mode);
}

void SelectionMask::selectPolygon(const QPolygon& polygon, SelectionMode mode) {
    if (m_mask.isNull()) return;
    QImage incoming(m_mask.size(), QImage::Format_Grayscale8);
    incoming.fill(0);

    QPainter painter(&incoming);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setBrush(Qt::white);
    painter.setPen(Qt::NoPen);
    painter.drawPolygon(polygon);
    painter.end();

    applyBooleanOp(incoming, mode);
}

void SelectionMask::selectPath(const QPainterPath& path, SelectionMode mode) {
    if (m_mask.isNull()) return;
    QImage incoming(m_mask.size(), QImage::Format_Grayscale8);
    incoming.fill(0);

    QPainter painter(&incoming);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setBrush(Qt::white);
    painter.setPen(Qt::NoPen);
    painter.drawPath(path);
    painter.end();

    applyBooleanOp(incoming, mode);
}

void SelectionMask::combineMask(const QImage& otherMask, SelectionMode mode) {
    if (otherMask.isNull()) return;
    QImage incoming = otherMask.format() == QImage::Format_Grayscale8 ? otherMask : otherMask.convertToFormat(QImage::Format_Grayscale8);
    applyBooleanOp(incoming, mode);
}

void SelectionMask::selectAll() {
    if (!m_mask.isNull()) {
        m_mask.fill(255);
    }
}

void SelectionMask::clear() {
    if (!m_mask.isNull()) {
        m_mask.fill(0);
    }
}

void SelectionMask::invert() {
    if (m_mask.isNull()) return;
    for (int y = 0; y < m_mask.height(); ++y) {
        uchar* line = m_mask.scanLine(y);
        for (int x = 0; x < m_mask.width(); ++x) {
            line[x] = static_cast<uchar>(255 - line[x]);
        }
    }
}

void SelectionMask::grow(int radius) {
    if (m_mask.isNull() || radius <= 0) return;
    QImage copy = m_mask.copy();
    int w = m_mask.width();
    int h = m_mask.height();

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (copy.constScanLine(y)[x] > 0) {
                int ymin = std::max(0, y - radius);
                int ymax = std::min(h - 1, y + radius);
                int xmin = std::max(0, x - radius);
                int xmax = std::min(w - 1, x + radius);
                for (int ny = ymin; ny <= ymax; ++ny) {
                    uchar* dstLine = m_mask.scanLine(ny);
                    for (int nx = xmin; nx <= xmax; ++nx) {
                        dstLine[nx] = 255;
                    }
                }
            }
        }
    }
}

void SelectionMask::shrink(int radius) {
    if (m_mask.isNull() || radius <= 0) return;
    invert();
    grow(radius);
    invert();
}

void SelectionMask::feather(int radius) {
    if (m_mask.isNull() || radius <= 0) return;
    // Fast box blur approximation of Gaussian feather
    QImage temp = m_mask.copy();
    int w = m_mask.width();
    int h = m_mask.height();

    // Horizontal pass
    for (int y = 0; y < h; ++y) {
        const uchar* src = temp.constScanLine(y);
        uchar* dst = m_mask.scanLine(y);
        for (int x = 0; x < w; ++x) {
            int sum = 0, count = 0;
            for (int k = -radius; k <= radius; ++k) {
                int nx = std::clamp(x + k, 0, w - 1);
                sum += src[nx];
                count++;
            }
            dst[x] = static_cast<uchar>(sum / count);
        }
    }

    // Vertical pass
    temp = m_mask.copy();
    for (int y = 0; y < h; ++y) {
        uchar* dst = m_mask.scanLine(y);
        for (int x = 0; x < w; ++x) {
            int sum = 0, count = 0;
            for (int k = -radius; k <= radius; ++k) {
                int ny = std::clamp(y + k, 0, h - 1);
                sum += temp.constScanLine(ny)[x];
                count++;
            }
            dst[x] = static_cast<uchar>(sum / count);
        }
    }
}

void SelectionMask::smooth() {
    feather(1);
    for (int y = 0; y < m_mask.height(); ++y) {
        uchar* line = m_mask.scanLine(y);
        for (int x = 0; x < m_mask.width(); ++x) {
            line[x] = line[x] > 127 ? 255 : 0;
        }
    }
}

QRect SelectionMask::getBoundingRect() const {
    if (m_mask.isNull()) return QRect();

    int minX = m_mask.width(), maxX = -1;
    int minY = m_mask.height(), maxY = -1;

    for (int y = 0; y < m_mask.height(); ++y) {
        const uchar* line = m_mask.constScanLine(y);
        for (int x = 0; x < m_mask.width(); ++x) {
            if (line[x] > 10) {
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
        }
    }

    if (maxX < minX || maxY < minY) return QRect();
    return QRect(minX, minY, maxX - minX + 1, maxY - minY + 1);
}

QPainterPath SelectionMask::getOutlinePath() const {
    QPainterPath path;
    if (isEmpty()) return path;

    QRect r = getBoundingRect();
    if (r.isEmpty()) return path;

    // Fast marching boundary path
    int w = m_mask.width();
    int h = m_mask.height();

    // Trace boundary segments
    for (int y = r.top(); y <= r.bottom(); ++y) {
        const uchar* line = m_mask.constScanLine(y);
        const uchar* lineAbove = (y > 0) ? m_mask.constScanLine(y - 1) : nullptr;
        const uchar* lineBelow = (y < h - 1) ? m_mask.constScanLine(y + 1) : nullptr;

        for (int x = r.left(); x <= r.right(); ++x) {
            bool current = line[x] > 127;
            if (!current) continue;

            // Top edge
            if (!lineAbove || lineAbove[x] <= 127) {
                path.moveTo(x, y);
                path.lineTo(x + 1, y);
            }
            // Bottom edge
            if (!lineBelow || lineBelow[x] <= 127) {
                path.moveTo(x, y + 1);
                path.lineTo(x + 1, y + 1);
            }
            // Left edge
            if (x == 0 || line[x - 1] <= 127) {
                path.moveTo(x, y);
                path.lineTo(x, y + 1);
            }
            // Right edge
            if (x == w - 1 || line[x + 1] <= 127) {
                path.moveTo(x + 1, y);
                path.lineTo(x + 1, y + 1);
            }
        }
    }

    return path;
}

} // namespace QuickCanvas
