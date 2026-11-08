#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "app/VectorIcons.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "NodeButtonText.h"
#include "canvas/NodeLayout.h"
#include "canvas/PromptProcessorLayout.h"
#include "core/text/TextNodeStates.h"
#include "services/PreviewImageCache.h"
#include <QFile>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QSvgRenderer>

namespace Rendering::Nodes {

void paintPromptProcessor(const NodePaintContext &context) {
    using L = Canvas::PromptProcessorLayout;
    using Icon = UI::IconType;
    auto &p = context.painter;
    const auto &node = context.node;
    const L layout(node);
    const auto state = Core::Text::PromptProcessorNodeState::fromNode(node);
    const int hovered = node.getHoveredEditorControl();
    const bool busy = node.getProperty("is_enhancing", "false") == "true";
    const bool multiview = layout.multiview;

    const QColor accent = UI::Theme::color(0, 126, 174), proAccent = UI::Theme::secondary().darker(130);
    const QColor ink = UI::Theme::color(222, 238, 255), label = UI::Theme::color(128, 203, 225);
    const QColor dimmed = UI::Theme::color(78, 94, 113), white = UI::Theme::color(255, 255, 255);
    const QColor rest = UI::Theme::color(24, 36, 52), over = UI::Theme::color(29, 77, 101);

    const auto panel = [&](const QRectF &rect, const QColor &fill) {
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawRoundedRect(rect, 8.0, 8.0);
    };
    const auto face = [&](const QRectF &rect, int id, bool checked, bool enabled, const QColor &active) {
        p.setPen(Qt::NoPen);
        p.setBrush(checked ? active : (hovered == id && enabled) ? over : rest);
        p.drawRoundedRect(rect, 6.0, 6.0);
    };
    const auto glyph = [&](const QRectF &rect, Icon type, double size, const QColor &color) {
        auto svg = UI::VectorIcons::getSvgTemplate(type);
        svg.replace("COLOR", color.name());
        QSvgRenderer vector(svg.toUtf8());
        vector.render(&p, QRectF(rect.center() - QPointF(size / 2, size / 2), QSizeF(size, size)));
    };
    const auto textButton = [&](const QRectF &rect, const QString &text, int id, bool checked, bool enabled, const QColor &active) {
        face(rect, id, checked, enabled, active);
        p.setPen(!enabled ? dimmed : checked ? white : ink);
        p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
        drawButtonText(p, rect.adjusted(6, 0, -6, 0), text, hovered == id && enabled);
    };
    const auto iconButton = [&](const QRectF &rect, Icon type, int id, bool enabled = true) {
        face(rect, id, false, enabled, accent);
        glyph(rect, type, 14, enabled ? UI::Theme::primary() : dimmed);
    };
    const auto panelTitle = [&](const QRectF &rect, const QString &text, double reservedRight) {
        p.setPen(label);
        p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
        p.drawText(QRectF(rect.x() + 10, rect.y(), rect.width() - 10 - reservedRight, L::kPanelHeader), Qt::AlignVCenter | Qt::AlignLeft,
                   QFontMetricsF(p.font()).elidedText(text, Qt::ElideRight, rect.width() - 10 - reservedRight));
    };

    // Mode tabs
    for (int i = 0; i < 2; ++i) {
        const auto rect = layout.tab(i);
        const int id = L::TabStandard + i;
        const bool checked = multiview == (i == 1);
        face(rect, id, checked, true, accent);
        const QColor color = checked ? white : ink;
        glyph(QRectF(rect.left() + 8, rect.top(), 18, rect.height()), i ? Icon::Cube3D : Icon::GenerationBolt, 14, color);
        p.setPen(color);
        p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
        drawButtonText(p, rect.adjusted(30, 0, -8, 0),
                       i ? L::text("Multiview Prompt Generator", "Multiview Prompt Generator") : L::text("Prompt Enhancer", "Улучшение промпта"),
                       hovered == id);
    }

    if (!multiview) {
        const auto input = layout.inputPanel(), output = layout.outputPanel();
        panel(input, UI::Theme::color(11, 19, 30));
        panel(output, UI::Theme::color(11, 19, 30));
        if (layout.textConnected) {
            glyph(QRectF(input.x() + 8, input.y(), 16, L::kPanelHeader), Icon::LinkChain, 13, UI::Theme::primary());
            panelTitle(input.adjusted(16, 0, 0, 0), L::text("Connected via node", "Подключено по узлу"), 10);
        } else {
            panelTitle(input, L::text("Input Prompts", "Входные промпты"), 72);
            iconButton(L::icon(input, 1), Icon::ReloadArrow, L::RandomWord);
            iconButton(L::icon(input, 0), Icon::ClipboardPaste, L::PasteInput);
        }
        panelTitle(output, L::text("Processed Result", "Обработанный результат"), 72);
        iconButton(L::icon(output, 1), Icon::Copy, L::CopyOutput, !state.prompt.empty());
        iconButton(L::icon(output, 0), Icon::Save, L::SaveOutput, !state.prompt.empty());

        const auto option = [&](int i, const QString &text, bool checked) {
            const auto rect = layout.option(i);
            if (hovered == L::SafePrompt + i && !busy) {
                p.setPen(Qt::NoPen);
                p.setBrush(over);
                p.drawRoundedRect(rect, 6.0, 6.0);
            }
            const QRectF box(rect.left() + 8, rect.center().y() - 7, 14, 14);
            p.setPen(QPen(UI::Theme::color(160, 196, 218), 1));
            p.setBrush(checked ? UI::Theme::primary() : UI::Theme::color(15, 23, 37));
            p.drawRoundedRect(box, 3, 3);
            if (checked) {
                p.setPen(QPen(UI::Theme::color(245, 252, 255), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                QPainterPath tick;
                tick.moveTo(box.left() + 3, box.top() + 7);
                tick.lineTo(box.left() + 6, box.top() + 10);
                tick.lineTo(box.right() - 3, box.top() + 4);
                p.drawPath(tick);
            }
            p.setPen(busy ? dimmed : ink);
            p.setFont(makeNodeFont(8.0f, QFont::Normal));
            p.drawText(rect.adjusted(30, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, text);
        };
        option(0, L::text("Safe for commercial use", "Безопасно для коммерческого использования"), state.safePrompt);
        option(1, L::text("Technical Prompt", "Технический промпт"), state.technicalPrompt);
    } else {
        const auto imagePanel = layout.imagePanel(), area = layout.imageArea();
        const auto hasImage = !layout.image.empty();
        panel(imagePanel, UI::Theme::color(11, 19, 30));
        if (node.getProperty("image_drop_hover", "0") == "1") {
            p.setPen(QPen(UI::Theme::primary(), 1.6));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(imagePanel.adjusted(1, 1, -1, -1), 8.0, 8.0);
        }
        panelTitle(imagePanel, L::text("Input Image (<Image 1>)", "Входное изображение (<Image 1>)"), layout.imageConnected ? 96 : 100);
        if (layout.imageConnected) {
            const QRectF badge(imagePanel.right() - 8 - 72, imagePanel.top() + 5, 72, 18);
            auto fill = UI::Theme::primary();
            fill.setAlpha(46);
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawRoundedRect(badge, 5, 5);
            p.setPen(UI::Theme::primary());
            p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
            p.drawText(badge, Qt::AlignCenter, L::text("Connected", "Подключено"));
        } else {
            iconButton(L::icon(imagePanel, hasImage ? 2 : 1), Icon::ClipboardPaste, L::ImagePaste);
            iconButton(L::icon(imagePanel, hasImage ? 1 : 0), Icon::Folder, L::ImageUpload);
            if (hasImage)
                iconButton(L::icon(imagePanel, 0), Icon::WinClose, L::ImageClear);
        }
        const bool areaHover = hovered == L::ImageBrowse || hovered == L::ImageCopy;
        const QImage preview = hasImage ? Services::PreviewImageCache::instance().get(QString::fromStdString(layout.image), 512) : QImage();
        if (!preview.isNull()) {
            panel(area, UI::Theme::color(18, 29, 43));
            const auto size = preview.size().scaled(area.adjusted(4, 4, -4, -4).size().toSize(), Qt::KeepAspectRatio);
            p.drawImage(QRectF(area.center() - QPointF(size.width() / 2., size.height() / 2.), QSizeF(size)), preview);
            if (areaHover) {
                face(layout.imageCopy(), L::ImageCopy, false, true, accent);
                glyph(layout.imageCopy(), Icon::Copy, 16, UI::Theme::primary());
            }
        } else {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(areaHover ? UI::Theme::primary() : UI::Theme::color(51, 65, 85), areaHover ? 1.6 : 1.0, Qt::DashLine));
            p.drawRoundedRect(area, 6.0, 6.0);
            glyph(QRectF(area.x(), area.center().y() - 26, area.width(), 26), Icon::Image, 22, UI::Theme::color(120, 146, 169));
            p.setPen(UI::Theme::color(139, 170, 190));
            p.setFont(makeNodeFont(7.5f, QFont::Normal));
            p.drawText(QRectF(area.x() + 12, area.center().y() + 2, area.width() - 24, 34), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
                       L::text("Paste image (Ctrl+V), drop file or connect node", "Вставьте изображение (Ctrl+V), перетащите файл или подключите узел"));
        }

        const auto prompt = layout.promptPanel(), result = layout.resultPanel();
        panel(prompt, UI::Theme::color(11, 19, 30));
        panel(result, UI::Theme::color(11, 19, 30));
        panelTitle(prompt, L::text("Input Prompt (Architect)", "Входной промпт (Архитектор)"), 100);
        iconButton(L::icon(prompt, 2), Icon::ResetCanvasLoop, L::ResetPrompt);
        iconButton(L::icon(prompt, 1), Icon::ClipboardPaste, L::PastePrompt);
        iconButton(L::icon(prompt, 0), Icon::Copy, L::CopyPrompt);
        panelTitle(result, L::text("Generated Turnaround Prompt", "Полученный ответ (Мультивью)"), 72);
        iconButton(L::icon(result, 1), Icon::Copy, L::CopyResult, !state.multiviewOutput.empty());
        iconButton(L::icon(result, 0), Icon::Save, L::SaveResult, !state.multiviewOutput.empty());
    }

    for (const auto &field : Canvas::NodeLayout::getTextFields(node))
        renderNodeTextField(p, node, field.fieldKey, context.textController);

    // Action bar: model, run, run the chain
    const bool pro = (multiview ? state.multiviewModel : state.model) == "pro";
    panel(layout.modelGroup(), UI::Theme::color(11, 19, 30));
    textButton(layout.model(0), "Flash", L::ModelFlash, !pro, !busy, accent);
    textButton(layout.model(1), "Pro", L::ModelPro, pro, !busy, proAccent);
    const QString run = multiview ? (busy ? L::text("Generating Multiview Prompt...", "Анализ и генерация...")
                                          : L::text("Generate Multiview Prompt", "Сгенерировать мультивью промпт"))
                                  : (busy ? L::text("Processing...", "Обработка...") : L::text("Process Prompt", "Обработать промпт"));
    textButton(layout.enhance(), run, L::Enhance, !busy, !busy, accent);
    face(layout.chain(), L::Chain, !busy, !busy, proAccent);
    glyph(layout.chain(), Icon::ChevronRight, 20, busy ? dimmed : white);
}

void paintTranslator(const NodePaintContext &context) {
    auto &p = context.painter;
    const auto &node = context.node;
    const auto *textController = context.textController;
    const float nw = context.width;

    auto state = Core::Text::TranslatorNodeState::fromNode(node);
    auto fields = Canvas::NodeLayout::getTextFields(node);
    QRectF inputRect, outputRect;
    for (const auto &f : fields) {
        if (f.fieldKey == "content")
            inputRect = f.bounds;
        else if (f.fieldKey == "translated_text")
            outputRect = f.bounds;
    }

    // Top action bar (y = 40, h = 28)
    float barY = 40.0f;
    float barH = 28.0f;

    // Target language dropdown pill
    const auto *langInfo = Core::Text::TranslatorNodeState::findLanguage(state.targetLanguage);
    QString langLabel =
        langInfo ? QString("%1 %2 ▾").arg(QString::fromStdString(langInfo->flag),
                                          QString::fromStdString(langInfo->code.substr(0, 2)).toUpper())
                 : QString::fromStdString(state.targetLanguage).toUpper() + " ▾";
    QRectF langRect(12.0f, barY, 82.0f, barH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.drawRoundedRect(langRect, 5.0, 5.0);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(UI::Theme::color(226, 232, 240));
    p.drawText(langRect, Qt::AlignCenter, UI::I18n::text(langLabel));

    // Model toggle: Flash / Pro
    QRectF modelRect(langRect.right() + 6.0f, barY, 80.0f, barH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.drawRoundedRect(modelRect, 5.0, 5.0);

    bool isFlash = (state.model == "flash" || state.model.find("flash") != std::string::npos);
    QRectF flashPill(modelRect.left() + 2.0f, modelRect.top() + 2.0f, (modelRect.width() - 4.0f) * 0.5f,
                     barH - 4.0f);
    QRectF proPill(flashPill.right(), modelRect.top() + 2.0f, (modelRect.width() - 4.0f) * 0.5f, barH - 4.0f);

    p.setPen(Qt::NoPen);
    p.setBrush(isFlash ? UI::Theme::color(37, 99, 235) : UI::Theme::color(139, 92, 246));
    p.drawRoundedRect(isFlash ? flashPill : proPill, 3.0, 3.0);

    p.setFont(makeNodeFont(7.0f, isFlash ? QFont::Bold : QFont::Normal));
    p.setPen(isFlash ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(flashPill, Qt::AlignCenter, UI::I18n::text("Flash"));

    p.setFont(makeNodeFont(7.0f, !isFlash ? QFont::Bold : QFont::Normal));
    p.setPen(!isFlash ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(proPill, Qt::AlignCenter, UI::I18n::text("Pro"));

    // Paste button [📋]
    QRectF pasteBtnRect(modelRect.right() + 6.0f, barY, 28.0f, barH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(pasteBtnRect, 5.0, 5.0);
    p.setFont(makeNodeFont(8.0f, QFont::Normal));
    p.setPen(Qt::white);
    p.drawText(pasteBtnRect, Qt::AlignCenter, UI::I18n::text("📋"));

    // Translate button
    float transBtnX = pasteBtnRect.right() + 6.0f;
    float transBtnW = nw - transBtnX - 12.0f;
    QRectF transBtnRect(transBtnX, barY, transBtnW, barH);

    bool isBusy = (node.getProperty("is_translating", "false") == "true");
    p.setPen(Qt::NoPen);
    p.setBrush(isBusy ? UI::Theme::color(71, 85, 105) : UI::Theme::color(37, 99, 235));
    p.drawRoundedRect(transBtnRect, 5.0, 5.0);
    p.setFont(makeNodeFont(8.0f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(transBtnRect, Qt::AlignCenter, UI::I18n::text(isBusy ? "⏳ Translating..." : "🌐 Translate"));

    // Source section label and clear button
    QRectF inLabelRect(12.0f, inputRect.top() - 18.0f, nw - 50.0f, 16.0f);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(UI::Theme::color(148, 163, 184));
    p.drawText(inLabelRect, Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text("SOURCE TEXT"));

    // Clear button [✖]
    QRectF clearBtnRect(nw - 30.0f, inputRect.top() - 18.0f, 18.0f, 18.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(clearBtnRect, 3.0, 3.0);
    p.setFont(makeNodeFont(7.5f, QFont::Normal));
    p.setPen(UI::Theme::color(203, 213, 225));
    p.drawText(clearBtnRect, Qt::AlignCenter, UI::I18n::text("✖"));

    // Render source text field
    renderNodeTextField(p, node, "content", textController);

    // Output section label and copy button
    QRectF outLabelRect(12.0f, outputRect.top() - 18.0f, nw - 50.0f, 16.0f);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(UI::Theme::color(148, 163, 184));
    p.drawText(outLabelRect, Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text("TRANSLATED TEXT"));

    // Copy button [📋]
    QRectF copyBtnRect(nw - 30.0f, outputRect.top() - 18.0f, 18.0f, 18.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(copyBtnRect, 3.0, 3.0);
    p.setFont(makeNodeFont(8.0f, QFont::Normal));
    p.setPen(Qt::white);
    p.drawText(copyBtnRect, Qt::AlignCenter, UI::I18n::text("📋"));

    // Render output text field
    renderNodeTextField(p, node, "translated_text", textController);
}

} // namespace Rendering::Nodes
