#pragma once
#include "NodeEntity.h"
#include "app/Localization.h"
#include <QRectF>
#include <QString>
#include <algorithm>

namespace Canvas {
// Geometry of the Prompt Processor, shared by painting, hit testing and the text fields.
struct PromptProcessorLayout {
    enum Control {
        TabStandard, TabMultiview,
        RandomWord, PasteInput, CopyOutput, SaveOutput,
        SafePrompt, TechnicalPrompt,
        ModelFlash, ModelPro, Enhance, Chain,
        ImagePaste, ImageUpload, ImageClear, ImageCopy, ImageBrowse,
        ResetPrompt, PastePrompt, CopyPrompt, CopyResult, SaveResult
    };
    static constexpr float kPanelHeader = 28.f, kColumnsHeight = 176.f, kBarHeight = 36.f;

    float x{16}, width, nodeH, tabsY, barY;
    bool multiview, textConnected, imageConnected;
    std::string image;

    static QString text(const char *en, const char *ru) {
        return UI::I18n::Controller::instance().language() == "RU" ? QString::fromUtf8(ru) : QString::fromUtf8(en);
    }
    // The connected image wins over the one stored in the node.
    static std::string effectiveImage(const NodeEntity &node) {
        const auto linked = node.getProperty("prompt_processor_upstream_image", "");
        return linked.empty() ? node.getProperty("prompt_processor_local_image", "") : linked;
    }

    explicit PromptProcessorLayout(const NodeEntity &node)
        : width(node.getBounds().width - 32), nodeH(node.getBounds().height), tabsY(node.getHeaderHeight() + 10),
          barY(nodeH - 16 - kBarHeight), multiview(node.getProperty("prompt_processor_tab", "standard") == "multiview"),
          textConnected(node.getProperty("prompt_processor_text_connected", "0") == "1"),
          imageConnected(node.getProperty("prompt_processor_image_connected", "0") == "1"),
          image(effectiveImage(node)) {}

    QRectF tab(int i) const { return {x + i * (width + 6) / 2, tabsY, (width - 6) / 2, 34}; }
    float top() const { return tabsY + 42; }

    // Standard tab: two stacked panels, then the option row.
    float optionsY() const { return barY - 36; }
    float sectionHeight() const { return std::max(70.f, (optionsY() - 8 - top() - 8) / 2); }
    QRectF inputPanel() const { return {x, top(), width, sectionHeight()}; }
    QRectF outputPanel() const { return {x, top() + sectionHeight() + 8, width, sectionHeight()}; }
    QRectF option(int i) const { return {x + i * (width + 8) / 2, optionsY(), (width - 8) / 2, 28}; }

    // Multiview tab: the image grows with the node above two fixed-height columns.
    float columnsY() const { return barY - 8 - kColumnsHeight; }
    QRectF imagePanel() const { return {x, top(), width, std::max(70.f, columnsY() - 8 - top())}; }
    QRectF imageArea() const { return imagePanel().adjusted(8, kPanelHeader, -8, -8); }
    QRectF promptPanel() const { return {x, columnsY(), (width - 8) / 2, kColumnsHeight}; }
    QRectF resultPanel() const { return {x + (width + 8) / 2, columnsY(), (width - 8) / 2, kColumnsHeight}; }
    QRectF imageCopy() const { const auto c = imageArea().center(); return {c.x() - 16, c.y() - 16, 32, 32}; }

    static QRectF field(const QRectF &panel) { return panel.adjusted(8, kPanelHeader, -8, -8); }
    // Icon buttons of a panel header, counted from its right edge.
    static QRectF icon(const QRectF &panel, int fromRight) {
        return {panel.right() - 8 - 24 - fromRight * 28, panel.top() + 3, 24, 22};
    }

    QRectF modelGroup() const { return {x, barY, 112, kBarHeight}; }
    QRectF model(int i) const { return {x + 3 + i * 53, barY + 3, 53, kBarHeight - 6}; }
    QRectF chain() const { return {x + width - kBarHeight, barY, kBarHeight, kBarHeight}; }
    QRectF enhance() const { return {x + 120, barY, std::max(40.f, width - 120 - 8 - kBarHeight), kBarHeight}; }

    int hit(QPointF p) const {
        for (int i = 0; i < 2; ++i)
            if (tab(i).contains(p))
                return TabStandard + i;
        for (int i = 0; i < 2; ++i)
            if (model(i).contains(p))
                return ModelFlash + i;
        if (enhance().contains(p))
            return Enhance;
        if (chain().contains(p))
            return Chain;
        if (!multiview) {
            if (!textConnected) {
                if (icon(inputPanel(), 1).contains(p))
                    return RandomWord;
                if (icon(inputPanel(), 0).contains(p))
                    return PasteInput;
            }
            if (icon(outputPanel(), 1).contains(p))
                return CopyOutput;
            if (icon(outputPanel(), 0).contains(p))
                return SaveOutput;
            for (int i = 0; i < 2; ++i)
                if (option(i).contains(p))
                    return SafePrompt + i;
            return -1;
        }
        if (!imageConnected) {
            const int shift = image.empty() ? 0 : 1;
            if (icon(imagePanel(), shift + 1).contains(p))
                return ImagePaste;
            if (icon(imagePanel(), shift).contains(p))
                return ImageUpload;
            if (shift && icon(imagePanel(), 0).contains(p))
                return ImageClear;
        }
        if (!image.empty() && imageCopy().contains(p))
            return ImageCopy;
        if (imageArea().contains(p))
            return ImageBrowse;
        if (icon(promptPanel(), 2).contains(p))
            return ResetPrompt;
        if (icon(promptPanel(), 1).contains(p))
            return PastePrompt;
        if (icon(promptPanel(), 0).contains(p))
            return CopyPrompt;
        if (icon(resultPanel(), 1).contains(p))
            return CopyResult;
        if (icon(resultPanel(), 0).contains(p))
            return SaveResult;
        return -1;
    }

    // The area a control occupies; used to anchor its tooltip.
    QRectF rect(int control) const {
        switch (control) {
        case TabStandard: case TabMultiview: return tab(control - TabStandard);
        case ModelFlash: case ModelPro: return model(control - ModelFlash);
        case Enhance: return enhance();
        case Chain: return chain();
        case RandomWord: return icon(inputPanel(), 1);
        case PasteInput: return icon(inputPanel(), 0);
        case CopyOutput: return icon(outputPanel(), 1);
        case SaveOutput: return icon(outputPanel(), 0);
        case SafePrompt: case TechnicalPrompt: return option(control - SafePrompt);
        case ImagePaste: return icon(imagePanel(), image.empty() ? 1 : 2);
        case ImageUpload: return icon(imagePanel(), image.empty() ? 0 : 1);
        case ImageClear: return icon(imagePanel(), 0);
        case ImageCopy: return imageCopy();
        case ImageBrowse: return imageArea();
        case ResetPrompt: return icon(promptPanel(), 2);
        case PastePrompt: return icon(promptPanel(), 1);
        case CopyPrompt: return icon(promptPanel(), 0);
        case CopyResult: return icon(resultPanel(), 1);
        case SaveResult: return icon(resultPanel(), 0);
        default: return {};
        }
    }
};
} // namespace Canvas
