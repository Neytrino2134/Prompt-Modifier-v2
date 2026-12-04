#pragma once
#include "NodeEntity.h"
#include "app/Localization.h"
#include <QFile>
#include <QRectF>
#include <QString>
#include <algorithm>
#include <array>

namespace Canvas {
// Geometry of the 3D Generation node, shared by painting, hit testing, cursors and the text field.
struct ThreeDGeneratorLayout {
    enum Control {
        TabMultiview, TabImage, KeyBanner,
        ViewInputs, ViewRender, Upload, Paste, ClearAll,
        Slot0, Slot1, Slot2, Slot3,
        SlotClear0, SlotClear1, SlotClear2, SlotClear3,
        ModelPrev, ModelName, ModelNext, FaceLimit,
        Quality0, Quality1, Quality2,
        OptTexture, OptPbr, OptQuad, OptAutoSave,
        Balance, LoadTask, CopyTask, DismissError,
        Generate, SaveGlb, OpenViewer,
        ProviderTripo, ProviderHy3d, OptBake, OptStyle
    };
    static constexpr float kPanelHeader = 28.f, kBarHeight = 36.f, kStatusHeight = 26.f;
    static constexpr float kPromptHeight = 74.f, kSettingsHeight = 166.f, kProviderHeight = 26.f;
    static constexpr std::array<const char *, 4> kViews{"front", "left", "back", "right"};

    float x{16}, width, nodeH, providerY, tabsY, barY;
    // hy3d: Tencent Hy3D. Its first tab is "Text to 3D" instead of "Multiview to 3D" (multiview is not supported yet).
    bool hy3d, textMode, multiview, render, keyMissing, busy, hasModel, hasTask, hasError;
    std::array<std::string, 4> images;

    static QString text(const char *en, const char *ru) {
        return UI::I18n::Controller::instance().language() == "RU" ? QString::fromUtf8(ru) : QString::fromUtf8(en);
    }
    static bool isBusy(const std::string &status) { return status == "uploading" || status == "queued" || status == "running"; }
    // The front view falls back to the image dropped on the node.
    static std::string slotPath(const NodeEntity &node, int i) {
        auto path = node.getProperty(std::string("threed_") + kViews[size_t(i)] + "_path", "");
        if (path.empty() && i == 0) path = node.getImagePathA();
        return path;
    }

    ThreeDGeneratorLayout(const NodeEntity &node, bool apiKeyMissing)
        : width(node.getBounds().width - 32), nodeH(node.getBounds().height), providerY(node.getHeaderHeight() + 10),
          tabsY(providerY + kProviderHeight + 6), barY(nodeH - 16 - kBarHeight),
          hy3d(node.getProperty("threed_provider", "tripo") == "hy3d"),
          textMode(hy3d && node.getProperty("threed_mode", "multiview_to_3d") == "text_to_3d"),
          multiview(!hy3d && node.getProperty("threed_mode", "multiview_to_3d") == "multiview_to_3d"),
          render(node.getProperty("threed_tab", "preview3d") == "rendered"), keyMissing(apiKeyMissing),
          busy(isBusy(node.getProperty("threed_status", "idle"))),
          hasModel(!node.getProperty("threed_model_url", "").empty()), hasTask(!node.getProperty("threed_task_id", "").empty()),
          hasError(!node.getProperty("threed_error", "").empty()) {
        for (int i = 0; i < 4; ++i) images[size_t(i)] = slotPath(node, i);
    }

    int slotCount() const { return textMode ? 0 : multiview ? 4 : 1; }
    int optionCount() const { return hy3d ? 6 : 4; }
    float settingsHeight() const { return hy3d ? kSettingsHeight + 28 : kSettingsHeight; }
    bool anyImage() const {
        for (int i = 0; i < slotCount(); ++i)
            if (!images[size_t(i)].empty()) return true;
        return false;
    }

    QRectF provider(int i) const { return {x + i * (width + 6) / 2, providerY, (width - 6) / 2, kProviderHeight}; }
    QRectF tab(int i) const { return {x + i * (width + 6) / 2, tabsY, (width - 6) / 2, 34}; }
    float top() const { return tabsY + 42; }
    QRectF banner() const { return {x, top(), width, 30}; }
    float bodyTop() const { return keyMissing ? top() + 38 : top(); }

    float statusY() const { return barY - 8 - kStatusHeight; }
    QRectF settingsPanel() const { return {x, statusY() - 8 - settingsHeight(), width, settingsHeight()}; }
    QRectF promptPanel() const { return {x, settingsPanel().top() - 8 - kPromptHeight, width, kPromptHeight}; }
    QRectF imagePanel() const { return {x, bodyTop(), width, std::max(96.f, float(promptPanel().top()) - 8 - bodyTop())}; }
    QRectF imageArea() const { return imagePanel().adjusted(8, kPanelHeader, -8, -8); }

    static QRectF field(const QRectF &panel) { return panel.adjusted(8, kPanelHeader, -8, -8); }
    // Icon buttons of a panel header, counted from its right edge.
    static QRectF icon(const QRectF &panel, int fromRight) { return {panel.right() - 8 - 24 - fromRight * 28, panel.top() + 3, 24, 22}; }
    QRectF view(int i) const { const auto p = imagePanel(); return {p.left() + 6 + i * 78, p.top() + 3, 76, 22}; }

    QRectF slot(int i) const {
        const auto a = imageArea();
        if (!multiview) return a;
        const float w = float(a.width() - 6) / 2, h = float(a.height() - 6) / 2;
        return {a.left() + (i % 2) * (w + 6), a.top() + (i / 2) * (h + 6), w, h};
    }
    QRectF slotClear(int i) const { const auto s = slot(i); return {s.right() - 26, s.top() + 4, 22, 22}; }

    // Settings: model stepper and face limit, texture quality, four options.
    float row(int i) const { return float(settingsPanel().top()) + kPanelHeader + i * 36; }
    QRectF balance() const { const auto p = settingsPanel(); return {p.right() - 8 - 96, p.top() + 3, 96, 22}; }
    QRectF modelPrev() const { return {x + 8, row(0), 30, 30}; }
    QRectF modelNext() const { return {modelName().right() + 4, row(0), 30, 30}; }
    QRectF modelName() const { return {x + 42, row(0), std::max(60.f, width - 16 - 140 - 8 - 68), 30}; }
    QRectF faceLimit() const { return {x + width - 8 - 140, row(0), 140, 30}; }
    QRectF quality(int i) const { const float w = (width - 16 - 8) / 3; return {x + 8 + i * (w + 4), row(1), w, 30}; }
    QRectF option(int i) const {
        const float w = (width - 16 - 6) / 2;
        return {x + 8 + (i % 2) * (w + 6), row(2) + (i / 2) * 28, w, 26};
    }

    QRectF status() const { return {x, statusY(), width, kStatusHeight}; }
    QRectF statusIcon(int fromRight) const { const auto s = status(); return {s.right() - 2 - 24 - fromRight * 28, s.top() + 2, 24, 22}; }
    QRectF openViewer() const { return {x + width - kBarHeight, barY, kBarHeight, kBarHeight}; }
    QRectF saveGlb() const { return {x + width - 2 * kBarHeight - 8, barY, kBarHeight, kBarHeight}; }
    QRectF generate() const { return {x, barY, width - 2 * kBarHeight - 16, kBarHeight}; }

    int optionControl(int i) const { return i < 4 ? OptTexture + i : OptBake + (i - 4); }

    int hit(QPointF p) const {
        for (int i = 0; i < 2; ++i)
            if (provider(i).contains(p)) return ProviderTripo + i;
        for (int i = 0; i < 2; ++i)
            if (tab(i).contains(p)) return TabMultiview + i;
        if (keyMissing && banner().contains(p)) return KeyBanner;
        for (int i = 0; i < 2; ++i)
            if (view(i).contains(p)) return ViewInputs + i;
        if (!render && !textMode) {
            if (icon(imagePanel(), anyImage() ? 2 : 1).contains(p)) return Upload;
            if (icon(imagePanel(), anyImage() ? 1 : 0).contains(p)) return Paste;
            if (anyImage() && icon(imagePanel(), 0).contains(p)) return ClearAll;
            for (int i = 0; i < slotCount(); ++i) {
                if (!images[size_t(i)].empty() && slotClear(i).contains(p)) return SlotClear0 + i;
                if (slot(i).contains(p)) return Slot0 + i;
            }
        }
        if (!hy3d && balance().contains(p)) return Balance;
        if (modelPrev().contains(p)) return ModelPrev;
        if (modelName().contains(p)) return ModelName;
        if (modelNext().contains(p)) return ModelNext;
        if (faceLimit().contains(p)) return FaceLimit;
        for (int i = 0; i < 3; ++i)
            if (quality(i).contains(p)) return Quality0 + i;
        for (int i = 0; i < optionCount(); ++i)
            if (option(i).contains(p)) return optionControl(i);
        if (hasError && !busy && statusIcon(0).contains(p)) return DismissError;
        const int shift = hasError && !busy ? 1 : 0;
        if (hasTask && statusIcon(shift).contains(p)) return CopyTask;
        if (!busy && statusIcon(shift + (hasTask ? 1 : 0)).contains(p)) return LoadTask;
        if (generate().contains(p)) return Generate;
        if (saveGlb().contains(p)) return SaveGlb;
        if (openViewer().contains(p)) return OpenViewer;
        return -1;
    }

    // The area a control occupies; used to anchor its tooltip.
    QRectF rect(int c) const {
        switch (c) {
        case TabMultiview: case TabImage: return tab(c - TabMultiview);
        case KeyBanner: return banner();
        case ViewInputs: case ViewRender: return view(c - ViewInputs);
        case Upload: return icon(imagePanel(), anyImage() ? 2 : 1);
        case Paste: return icon(imagePanel(), anyImage() ? 1 : 0);
        case ClearAll: return icon(imagePanel(), 0);
        case Slot0: case Slot1: case Slot2: case Slot3: return slot(c - Slot0);
        case SlotClear0: case SlotClear1: case SlotClear2: case SlotClear3: return slotClear(c - SlotClear0);
        case ModelPrev: return modelPrev();
        case ModelName: return modelName();
        case ModelNext: return modelNext();
        case FaceLimit: return faceLimit();
        case Quality0: case Quality1: case Quality2: return quality(c - Quality0);
        case OptTexture: case OptPbr: case OptQuad: case OptAutoSave: return option(c - OptTexture);
        case OptBake: case OptStyle: return option(4 + c - OptBake);
        case ProviderTripo: case ProviderHy3d: return provider(c - ProviderTripo);
        case Balance: return balance();
        case DismissError: return statusIcon(0);
        case CopyTask: return statusIcon(hasError && !busy ? 1 : 0);
        case LoadTask: return statusIcon((hasError && !busy ? 1 : 0) + (hasTask ? 1 : 0));
        case Generate: return generate();
        case SaveGlb: return saveGlb();
        case OpenViewer: return openViewer();
        default: return {};
        }
    }
};
} // namespace Canvas
