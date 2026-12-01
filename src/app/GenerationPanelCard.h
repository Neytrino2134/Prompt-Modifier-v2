#pragma once
#include "services/PreviewImageCache.h"
#include <QImageReader>
#include <QPainter>
#include <QStyledItemDelegate>

namespace UI {
enum GenerationCardRole { CardId = Qt::UserRole, CardFiles, CardImage, CardState, CardDetails, CardError };

inline QString generationCover(const QStringList& paths) {
    static const auto formats = QImageReader::supportedImageFormats();
    for (const auto& path : paths)
        if (formats.contains(path.section('.', -1).toLower().toLatin1())) return path;
    return {};
}

class GenerationCardDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override { return {0, 108}; }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        painter->save();
        painter->setClipRect(option.rect);
        painter->setRenderHint(QPainter::Antialiasing);
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const auto box = option.rect.adjusted(1, 1, -1, -1);
        painter->setPen(QColor(selected ? "#3f9ac5" : "#2b4564"));
        painter->setBrush(QColor(selected ? "#075782" : "#142033"));
        painter->drawRoundedRect(box, 8, 8);
        const auto id = index.data(CardId).toString();
        const auto path = index.data(CardImage).toString();
        const QRect cover(box.left() + 9, box.top() + 16, 72, 72);
        if (!path.isEmpty()) {
            painter->setPen(QColor("#304962"));
            painter->setBrush(QColor("#0c1725"));
            painter->drawRoundedRect(cover, 5, 5);
            const auto image = Services::PreviewImageCache::instance().getPanelPreview(path, 96);
            if (!image.isNull()) {
                const auto size = image.size().scaled(cover.size() - QSize(4, 4), Qt::KeepAspectRatio);
                painter->drawImage(QRect(cover.center() - QPoint(size.width()/2, size.height()/2), size), image);
            }
        }
        const auto more = menuRect(option.rect);
        const int left = path.isEmpty() ? box.left() + 10 : cover.right() + 10;
        const int right = id.isEmpty() ? box.right() - 9 : more.left() - 4;
        const int width = qMax(0, right - left);
        const auto line = [&](int y, const QString& value, const QColor& color, bool bold = false) {
            auto font = option.font;
            font.setBold(bold);
            painter->setFont(font);
            painter->setPen(color);
            const auto text = QFontMetrics(font).elidedText(value.simplified(), Qt::ElideRight, width);
            painter->drawText(QRect(left, box.top() + y, width, 21), Qt::AlignVCenter | Qt::AlignLeft, text);
        };
        line(9, index.data().toString(), QColor("#e2ecfa"), true);
        line(31, index.data(CardState).toString(), QColor("#63dce8"));
        line(53, index.data(CardDetails).toString(), QColor("#b4cce5"));
        line(75, index.data(CardError).toString(), QColor("#f08a8a"));
        if (!id.isEmpty()) {
            painter->setPen(QColor("#b4cce5"));
            painter->drawText(more, Qt::AlignCenter, QStringLiteral("⋯"));
        }
        painter->restore();
    }

    static QRect menuRect(const QRect& row) { return {row.right() - 30, row.top() + 7, 26, 24}; }
};
}
