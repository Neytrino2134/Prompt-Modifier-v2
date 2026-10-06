#include "NodePaintPrimitives.h"
#include "app/Application.h"
#include "canvas/NodeLayout.h"
#include "canvas/CanvasTextDocument.h"
#include "canvas/CanvasTextController.h"

namespace Rendering::Nodes {

void renderNodeTextField(
    QPainter& p,
    const Canvas::NodeEntity& node,
    const std::string& fieldKey,
    const Canvas::CanvasTextController* textController
) {
    auto fieldOpt = Canvas::NodeLayout::findTextField(node, fieldKey);
    if (!fieldOpt) return;
    const auto& spec = *fieldOpt;

    bool isActive = textController && textController->isFieldActive(node.getId(), fieldKey);
    const auto* session = isActive ? textController->getSession() : nullptr;

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    // Background & Border
    p.setPen(QPen(isActive ? spec.focusedBorderColor : spec.borderColor, isActive ? 1.2 : 1.0));
    p.setBrush(spec.backgroundColor);
    p.drawRoundedRect(spec.bounds, spec.borderRadius, spec.borderRadius);

    // Text & Caret
    if (session) {
        const_cast<Canvas::CanvasTextDocument&>(session->doc).draw(
            &p,
            spec.innerRect(),
            session->cursorPosition,
            session->anchorPosition,
            session->caretVisible,
            session->scrollY
        );
    } else {
        Canvas::CanvasTextDocument doc;
        QString text;
        if (fieldKey == "instructions") {
            text = QString::fromStdString(node.getProperty("instructions", ""));
        } else if (fieldKey == "threed_prompt") {
            text = QString::fromStdString(node.getProperty("threed_prompt", ""));
            if (text.isEmpty()) text = QString::fromStdString(node.getContentText());
        } else {
            text = QString::fromStdString(node.getContentText());
        }
        doc.setup(spec, text);
        doc.draw(&p, spec.innerRect(), -1, -1, false, 0.0f);
    }

    p.restore();
}

QFont makeNodeFont(float pointSize, QFont::Weight weight) {
    return App::Application::getMainFont(pointSize, weight);
}

QString getModelDisplayName(const std::string& modelId) {
    if (modelId == "imagen-4.0-generate-001") return "Imagen 4.0 (Quality)";
    if (modelId == "imagen-4.0-ultra-generate-preview-06-06") return "Imagen 4.0 Ultra (Preview)";
    if (modelId == "imagen-3.0-generate-002" || modelId == "imagen-3") return "Imagen 3.0";
    if (modelId == "gemini-3-pro-image-preview") return "Gemini 3.0 Pro Image (Nano Banana Pro)";
    if (modelId == "gemini-3.1-flash-image") return "Gemini 3.1 Flash Image (Nano Banana 2)";
    if (modelId == "gemini-3.1-flash-image-preview") return "Gemini 3.1 Flash Image Preview (Nano Banana 2 Lite)";
    if (modelId == "gemini-2.5-flash-image") return "Gemini 2.5 Flash Image (Nano Banana)";
    if (modelId == "gpt-image-2.5-flare") return "GPT-Image-2.5 Flare (Fast / Primary)";
    if (modelId == "gpt-image-2.5-sunburst") return "GPT-Image-2.5 Sunburst (High Precision / Edits)";
    if (modelId == "gpt-image-2") return "GPT-Image-2 (OpenAI)";
    if (modelId == "dall-e-3") return "DALL·E 3 (OpenAI - Natural/HD)";
    if (modelId == "dall-e-2") return "DALL·E 2 (OpenAI - Fast)";
    if (modelId.empty()) return "Gemini 2.5 Flash Image (Nano Banana)";
    return QString::fromStdString(modelId);
}

void drawHeaderIcon(QPainter& p, float cx, float cy, int iconIdx, const QColor& color) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(color, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);

    switch (iconIdx) {
        case 0: { // Close ✕
            p.drawLine(QPointF(cx - 2.8, cy - 2.8), QPointF(cx + 2.8, cy + 2.8));
            p.drawLine(QPointF(cx + 2.8, cy - 2.8), QPointF(cx - 2.8, cy + 2.8));
            break;
        }
        case 1: { // Detach / Popout ↗
            p.drawRoundedRect(QRectF(cx - 3.8, cy - 2.0, 5.8, 5.8), 0.8, 0.8);
            p.drawLine(QPointF(cx + 0.2, cy - 3.8), QPointF(cx + 3.8, cy - 3.8));
            p.drawLine(QPointF(cx + 3.8, cy - 3.8), QPointF(cx + 3.8, cy - 0.2));
            p.drawLine(QPointF(cx - 0.5, cy + 0.5), QPointF(cx + 3.8, cy - 3.8));
            break;
        }
        case 2: { // Cut Connections ✂ (Crossing lines)
            p.drawLine(QPointF(cx - 3.2, cy - 3.2), QPointF(cx + 3.2, cy + 3.2));
            p.drawLine(QPointF(cx + 3.2, cy - 3.2), QPointF(cx - 3.2, cy + 3.2));
            p.drawEllipse(QPointF(cx - 2.8, cy + 2.8), 1.0, 1.0);
            p.drawEllipse(QPointF(cx + 2.8, cy + 2.8), 1.0, 1.0);
            break;
        }
        case 3: { // Duplicate Node 🔲
            p.drawRoundedRect(QRectF(cx - 3.2, cy - 3.2, 6.4, 6.4), 1.2, 1.2);
            break;
        }
        case 4: { // Duplicate with Content ➕ [+]
            p.drawRoundedRect(QRectF(cx - 3.8, cy - 3.8, 7.6, 7.6), 1.2, 1.2);
            p.drawLine(QPointF(cx - 2.0, cy), QPointF(cx + 2.0, cy));
            p.drawLine(QPointF(cx, cy - 2.0), QPointF(cx, cy + 2.0));
            break;
        }
        case 5: { // Copy 📄
            p.drawRoundedRect(QRectF(cx - 3.6, cy - 2.0, 4.8, 5.6), 0.8, 0.8);
            p.drawRoundedRect(QRectF(cx - 1.2, cy - 3.6, 4.8, 5.6), 0.8, 0.8);
            break;
        }
        case 6: { // Paste 📋
            p.drawRoundedRect(QRectF(cx - 3.4, cy - 2.2, 6.8, 6.2), 0.8, 0.8);
            p.drawRoundedRect(QRectF(cx - 1.6, cy - 3.8, 3.2, 1.6), 0.4, 0.4);
            p.drawLine(QPointF(cx - 1.2, cy + 0.8), QPointF(cx + 0.0, cy + 2.0));
            p.drawLine(QPointF(cx + 0.0, cy + 2.0), QPointF(cx + 2.0, cy - 0.4));
            break;
        }
        case 7: { // Clear / Trash 🗑
            p.drawLine(QPointF(cx - 3.4, cy - 2.5), QPointF(cx + 3.4, cy - 2.5));
            p.drawLine(QPointF(cx - 1.2, cy - 3.8), QPointF(cx + 1.2, cy - 3.8));
            p.drawRoundedRect(QRectF(cx - 2.5, cy - 2.5, 5.0, 6.2), 0.8, 0.8);
            p.drawLine(QPointF(cx - 0.8, cy - 0.8), QPointF(cx - 0.8, cy + 2.5));
            p.drawLine(QPointF(cx + 0.8, cy - 0.8), QPointF(cx + 0.8, cy + 2.5));
            break;
        }
        case 8: { // Rename ✏
            p.drawLine(QPointF(cx - 2.8, cy + 2.8), QPointF(cx - 0.8, cy + 2.8));
            p.drawLine(QPointF(cx - 2.8, cy + 2.8), QPointF(cx - 2.8, cy + 0.8));
            p.drawLine(QPointF(cx - 2.8, cy + 2.8), QPointF(cx + 2.0, cy - 2.0));
            p.drawLine(QPointF(cx + 2.0, cy - 2.0), QPointF(cx + 3.2, cy - 0.8));
            p.drawLine(QPointF(cx + 3.2, cy - 0.8), QPointF(cx - 0.8, cy + 3.2));
            break;
        }
        case 9: { // Help ?
            p.drawEllipse(QPointF(cx, cy), 3.8, 3.8);
            p.setFont(makeNodeFont(5.5f, QFont::Bold));
            p.setPen(color);
            p.drawText(QRectF(cx - 3.5, cy - 4.5, 7.0, 9.0), Qt::AlignCenter, "?");
            break;
        }
    }
    p.restore();
}

void drawImageActionBar(QPainter& p, const QRectF& imgContainer, int hoveredBtn) {
    float pillW = 76.0f;
    float pillH = 26.0f;
    float pillX = imgContainer.right() - pillW - 6.0f;
    float pillY = imgContainer.top() + 6.0f;
    QRectF pillRect(pillX, pillY, pillW, pillH);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    // Dark slate background with subtle border matching the UI screenshot
    p.setPen(QPen(QColor(51, 65, 85, 200), 1.0));
    p.setBrush(QColor(15, 23, 42, 235));
    p.drawRoundedRect(pillRect, 6.0, 6.0);

    // 3 Buttons inside the pill:
    // Btn 0: Download (x: pillX + 4)
    // Btn 1: Copy (x: pillX + 27)
    // Btn 2: Close/Clear (x: pillX + 50)
    float btnW = 22.0f;
    float btnH = 20.0f;
    float btnY = pillY + 3.0f;

    for (int i = 0; i < 3; ++i) {
        float btnX = pillX + 4.0f + (i * 23.0f);
        QRectF btnRect(btnX, btnY, btnW, btnH);
        bool isHovered = (hoveredBtn == i);

        if (isHovered) {
            p.setPen(Qt::NoPen);
            p.setBrush(i == 2 ? QColor(239, 68, 68, 80) : QColor(56, 189, 248, 70));
            p.drawRoundedRect(btnRect, 4.0, 4.0);
        }

        QColor iconCol = isHovered ? (i == 2 ? QColor(248, 113, 113) : QColor(255, 255, 255)) : QColor(148, 163, 184);
        p.setPen(QPen(iconCol, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);

        float cx = btnRect.center().x();
        float cy = btnRect.center().y();

        if (i == 0) {
            // Download: arrow pointing down into tray
            p.drawLine(QPointF(cx, cy - 4.2), QPointF(cx, cy + 1.8));
            p.drawLine(QPointF(cx - 2.5, cy - 0.7), QPointF(cx, cy + 1.8));
            p.drawLine(QPointF(cx + 2.5, cy - 0.7), QPointF(cx, cy + 1.8));
            // Tray
            p.drawLine(QPointF(cx - 4.0, cy + 2.0), QPointF(cx - 4.0, cy + 4.5));
            p.drawLine(QPointF(cx - 4.0, cy + 4.5), QPointF(cx + 4.0, cy + 4.5));
            p.drawLine(QPointF(cx + 4.0, cy + 4.5), QPointF(cx + 4.0, cy + 2.0));
        } else if (i == 1) {
            // Copy: two overlapping rounded rectangles
            p.drawRoundedRect(QRectF(cx - 3.8, cy - 2.0, 5.2, 5.6), 1.0, 1.0);
            p.drawRoundedRect(QRectF(cx - 1.4, cy - 4.0, 5.2, 5.6), 1.0, 1.0);
        } else if (i == 2) {
            // Close / Clear: cross ✕
            p.drawLine(QPointF(cx - 2.8, cy - 2.8), QPointF(cx + 2.8, cy + 2.8));
            p.drawLine(QPointF(cx + 2.8, cy - 2.8), QPointF(cx - 2.8, cy + 2.8));
        }
    }

    p.restore();
}

} // namespace Rendering::Nodes
