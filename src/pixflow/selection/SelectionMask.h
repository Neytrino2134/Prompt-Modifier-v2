#pragma once

#include <QImage>
#include <QRect>
#include <QPolygon>
#include <QPainterPath>
#include <vector>

namespace QuickCanvas {

enum class SelectionMode {
    New,
    Add,
    Subtract,
    Intersect
};

class SelectionMask {
public:
    SelectionMask();
    explicit SelectionMask(const QSize& size);
    SelectionMask(int width, int height);

    bool isEmpty() const;
    QSize getSize() const { return m_mask.size(); }
    void resize(const QSize& size);

    const QImage& getMaskImage() const { return m_mask; }
    QImage& getMaskImage() { return m_mask; }

    uint8_t getAlpha(int x, int y) const;
    void setAlpha(int x, int y, uint8_t alpha);
    bool contains(const QPointF& pt) const;
    void translate(int dx, int dy);
    SelectionMask translated(int dx, int dy) const;

    // Primitive selection builders
    void selectRect(const QRect& rect, SelectionMode mode = SelectionMode::New);
    void selectEllipse(const QRect& rect, SelectionMode mode = SelectionMode::New);
    void selectPolygon(const QPolygon& polygon, SelectionMode mode = SelectionMode::New);
    void selectPath(const QPainterPath& path, SelectionMode mode = SelectionMode::New);
    void combineMask(const QImage& otherMask, SelectionMode mode = SelectionMode::New);

    // Global operations
    void selectAll();
    void clear();
    void invert();

    // Morphological & Refinement
    void grow(int radius);
    void shrink(int radius);
    void feather(int radius);
    void smooth();

    QRect getBoundingRect() const;
    QPainterPath getOutlinePath() const;

private:
    void applyBooleanOp(const QImage& incoming, SelectionMode mode);
    QImage m_mask;
};

} // namespace QuickCanvas
