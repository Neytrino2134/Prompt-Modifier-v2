#pragma once

#include <QTextDocument>
#include <QTextCursor>
#include <QPainter>
#include <QAbstractTextDocumentLayout>
#include <memory>
#include "NodeLayout.h"

namespace Canvas {

class CanvasTextDocument {
public:
    CanvasTextDocument();
    ~CanvasTextDocument();
    CanvasTextDocument(CanvasTextDocument&&) noexcept;
    CanvasTextDocument& operator=(CanvasTextDocument&&) noexcept;
    CanvasTextDocument(const CanvasTextDocument&) = delete;
    CanvasTextDocument& operator=(const CanvasTextDocument&) = delete;

    void setup(const NodeTextFieldSpec& spec, const QString& initialText);
    void setPlainText(const QString& text);
    QString toPlainText() const;

    void setDocumentWidth(float width);
    void updateLayout(const NodeTextFieldSpec& spec) {
        m_spec=spec;
        if(m_document->defaultFont()!=spec.font)m_document->setDefaultFont(spec.font);
        setDocumentWidth(float(spec.innerRect().width()));
    }

    int hitTest(const QPointF& innerPoint) const;
    QRectF cursorRect(int position) const;
    float documentHeight() const;
    float documentWidth() const;

    void draw(
        QPainter* painter,
        const QRectF& textInnerRect,
        int cursorPosition = -1,
        int anchorPosition = -1,
        bool drawCaret = false,
        float scrollY = 0.0f,
        float scrollX = 0.0f
    );

    QTextDocument* getDocument() { return m_document.get(); }
    const QTextDocument* getDocument() const { return m_document.get(); }
    const NodeTextFieldSpec& getSpec() const { return m_spec; }

private:
    std::unique_ptr<QTextDocument> m_document;
    NodeTextFieldSpec m_spec;
};

} // namespace Canvas
