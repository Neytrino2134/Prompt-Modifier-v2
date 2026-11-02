#include "CanvasTextDocument.h"
#include <QTextBlock>
#include <QTextLayout>
#include <QTextLine>
#include <algorithm>

namespace Canvas {

CanvasTextDocument::CanvasTextDocument() {
    m_document = std::make_unique<QTextDocument>();
    m_document->setDocumentMargin(0.0);
}

CanvasTextDocument::~CanvasTextDocument() = default;
CanvasTextDocument::CanvasTextDocument(CanvasTextDocument&&) noexcept = default;
CanvasTextDocument& CanvasTextDocument::operator=(CanvasTextDocument&&) noexcept = default;

void CanvasTextDocument::setup(const NodeTextFieldSpec& spec, const QString& initialText) {
    m_spec = spec;
    if (!m_document) {
        m_document = std::make_unique<QTextDocument>();
    }
    m_document->setDocumentMargin(0.0);
    m_document->setDefaultFont(spec.font);

    QTextOption opt(spec.alignment | Qt::AlignTop);
    opt.setWrapMode(spec.multiline && spec.wrap ? QTextOption::WrapAtWordBoundaryOrAnywhere : QTextOption::NoWrap);
    m_document->setDefaultTextOption(opt);

    float innerW = std::max(10.0f, static_cast<float>(spec.innerRect().width()));
    m_document->setTextWidth(spec.wrap?innerW:-1);
    m_document->setPlainText(initialText);
}

void CanvasTextDocument::setPlainText(const QString& text) {
    if (m_document) {
        m_document->setPlainText(text);
    }
}

QString CanvasTextDocument::toPlainText() const {
    return m_document ? m_document->toPlainText() : QString();
}

void CanvasTextDocument::setDocumentWidth(float width) {
    if (m_document) {
        const auto target=m_spec.wrap?std::max(10.0f,width):-1.f;
        if(m_document->textWidth()!=target)m_document->setTextWidth(target);
    }
}

int CanvasTextDocument::hitTest(const QPointF& innerPoint) const {
    if (!m_document || !m_document->documentLayout()) return 0;
    return std::clamp(m_document->documentLayout()->hitTest(innerPoint, Qt::FuzzyHit),0,m_document->characterCount()-1);
}

QRectF CanvasTextDocument::cursorRect(int position) const {
    if (!m_document) return QRectF(0, 0, 2, 14);

    int maxPos = std::max(0, m_document->characterCount() - 1);
    int pos = std::clamp(position, 0, maxPos);

    QTextBlock block = m_document->findBlock(pos);
    if (!block.isValid()) return QRectF(0, 0, 2, 14);

    QTextLayout* layout = block.layout();
    if (!layout) return QRectF(0, 0, 2, 14);

    int relativePos = pos - block.position();
    QTextLine line = layout->lineForTextPosition(relativePos);
    if (!line.isValid()) {
        if (layout->lineCount() > 0) {
            line = layout->lineAt(layout->lineCount() - 1);
        } else {
            return QRectF(layout->position().x(), layout->position().y(), 2, 14);
        }
    }

    qreal x = line.cursorToX(relativePos);
    qreal y = layout->position().y() + line.y();
    qreal h = std::max(12.0, line.height());
    return QRectF(x, y, 2.0, h);
}

float CanvasTextDocument::documentWidth() const {
    return m_document&&m_document->documentLayout()?float(m_document->documentLayout()->documentSize().width()):0.f;
}

float CanvasTextDocument::documentHeight() const {
    if (!m_document || !m_document->documentLayout()) return 0.0f;
    return static_cast<float>(m_document->documentLayout()->documentSize().height());
}

void CanvasTextDocument::draw(
    QPainter* painter,
    const QRectF& textInnerRect,
    int cursorPosition,
    int anchorPosition,
    bool drawCaret,
    float scrollY,
    float scrollX
) {
    if (!painter || !m_document || !m_document->documentLayout()) return;

    QString content = m_document->toPlainText();
    if (content.isEmpty() && !m_spec.placeholder.isEmpty() && cursorPosition < 0) {
        painter->save();
        painter->setFont(m_spec.font);
        painter->setPen(m_spec.placeholderColor);
        int flags = Qt::AlignTop | int(m_spec.alignment);
        if (m_spec.multiline) flags |= Qt::TextWordWrap;
        painter->drawText(textInnerRect, flags, m_spec.placeholder);
        painter->restore();
        return;
    }

    painter->save();
    painter->setClipRect(textInnerRect);
    painter->translate(textInnerRect.left()-scrollX, textInnerRect.top() - scrollY);

    QAbstractTextDocumentLayout::PaintContext ctx;
    ctx.palette.setColor(QPalette::Text, m_spec.textColor);

    if (cursorPosition >= 0 && anchorPosition >= 0 && cursorPosition != anchorPosition) {
        QAbstractTextDocumentLayout::Selection sel;
        sel.cursor = QTextCursor(m_document.get());
        sel.cursor.setPosition(anchorPosition);
        sel.cursor.setPosition(cursorPosition, QTextCursor::KeepAnchor);
        sel.format.setBackground(QColor(2, 132, 199));
        sel.format.setForeground(Qt::white);
        ctx.selections.append(sel);
    }

    if (cursorPosition >= 0 && drawCaret) {
        ctx.cursorPosition = cursorPosition;
    }

    m_document->documentLayout()->draw(painter, ctx);

    // Explicit high-contrast caret drawing when active and visible
    if (drawCaret && cursorPosition >= 0) {
        QRectF cr = cursorRect(cursorPosition);
        painter->setPen(QPen(QColor(56, 189, 248), 1.5, Qt::SolidLine, Qt::FlatCap));
        painter->drawLine(QPointF(cr.left(), cr.top()), QPointF(cr.left(), cr.bottom()));
    }

    painter->restore();
}

} // namespace Canvas
