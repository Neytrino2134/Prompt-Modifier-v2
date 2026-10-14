#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "NodeEntity.h"
#include <QRectF>
#include <array>
#include <algorithm>

namespace Canvas {
// Geometry is shared by painting, pointer hit testing and preview gestures.
struct ImageInputLayout {
    float nodeW, nodeH, contentX{16}, contentW, contentY, scale;
    float tabsY, tabsH, dropZoneY, dropZoneH, settingsY, settingsH;
    float optionsY, optionsH, assetSetY, assetSetH, actionRowY, actionRowH, sourceY, resultY;
    int mode, effectiveMode;
    enum ControlId {
        TabSingle = 0,
        TabCrop = 1,
        TabFrames = 2,
        TabGrid = 3,
        TabBatch = 4,
        BrowseBtn = 10,
        RowsMinus = 11,
        RowsPlus = 12,
        ColsMinus = 13,
        ColsPlus = 14,
        ToggleIncludeOrig = 15,
        ToggleBorderThick = 16,
        GridSubModeToggle = 17,
        AssetNameField = 18,
        DownloadZip = 19,
        SendToNote = 20,
        AddImages = 21,
        PasteImages = 22,
        ClearImages = 23,
        RemoveImage = 24,
        PreviousImages = 25,
        NextImages = 26,
        ProcessImages = 27,
        BatchCrop = 28,
        BatchGrid = 29,
        Individual = 30,
        ApplyAll = 31,
        ResetCurrent = 32,
        BorderMinus = 33,
        BorderPlus = 34,
        BorderMode = 35,
        FrameAdd = 40,
        FrameDuplicate = 41,
        FrameDelete = 42,
        FrameClear = 43,
        FrameColsMinus = 44,
        FrameColsPlus = 45,
        FrameRowsMinus = 46,
        FrameRowsPlus = 47,
        ResultsPrevious = 48,
        ResultsNext = 49,
        PresetBase = 100,
        AspectBase = 120,
        FramePresetBase = 140,
        SourceBase = 1000,
        ResultBase = 2000
    };
    static constexpr std::array<std::pair<int, int>, 12> grids{
        {{1, 1}, {1, 2}, {2, 1}, {2, 2}, {3, 3}, {3, 4}, {4, 3}, {4, 4}, {4, 5}, {5, 4}, {5, 5}, {0, 0}}};
    explicit ImageInputLayout(const NodeEntity &node) {
        nodeW = node.getBounds().width;
        nodeH = node.getBounds().height;
        contentW = nodeW - 32;
        contentY = node.getHeaderHeight() + 10;
        scale = std::clamp(nodeW / 600.f, .85f, 1.15f);
        mode = node.getImageInputMode();
        effectiveMode = mode == 4 ? (node.getBatchSubMode() == 0 ? 1 : 3) : mode;
        tabsY = contentY;
        tabsH = 48 * scale;
        settingsH = mode == 0 ? 0 : (effectiveMode == 1 ? 42 : effectiveMode == 2 ? 114 : 108) * scale;
        if (mode == 4)
            settingsH += 38 * scale;
        dropZoneY = tabsY + tabsH + 8;
        actionRowH = 34 * scale;
        actionRowY = nodeH - 16 - actionRowH;
        resultY = actionRowY - 8 - 68 * scale;
        assetSetH = 32 * scale;
        assetSetY = resultY - 8 - assetSetH;
        if (mode == 0) {
            resultY = actionRowY;
            assetSetY = actionRowY - 8 - assetSetH;
        }
        optionsH = mode == 4 ? 36 * scale : 0;
        optionsY = assetSetY - optionsH - 6;
        sourceY = optionsY - 8 - 104 * scale;
        settingsY = mode == 0 ? sourceY : sourceY - 8 - settingsH;
        dropZoneH = std::max(70.f, settingsY - 8 - dropZoneY);
    }
    QRectF modeTab(int i) const {
        float w = (contentW - 24) / 5;
        return {contentX + i * (w + 6), tabsY, w, tabsH};
    }
    int modeTabAt(QPointF p) const {
        for (int i = 0; i < 5; ++i)
            if (modeTab(i).contains(p))
                return i;
        return -1;
    }
    static int tabIndexToMode(int i) { return std::clamp(i, 0, 4); }
    static int modeToTabIndex(int i) { return std::clamp(i, 0, 4); }
    QRectF dropZone() const { return {contentX, dropZoneY, contentW, dropZoneH}; }
    // Five percent on each side; the source is fitted inside this viewport.
    QRectF imageViewport() const {
        const auto r = dropZone();
        return r.adjusted(r.width() * .05, r.height() * .05, -r.width() * .05, -r.height() * .05);
    }
    QRectF imageRect(const QSize &source) const {
        if (!source.isValid())
            return {};
        const auto viewport = imageViewport();
        const auto fitted = source.scaled(viewport.size().toSize(), Qt::KeepAspectRatio);
        return {viewport.center() - QPointF(fitted.width() / 2., fitted.height() / 2.), QSizeF(fitted)};
    }
    QRectF browseButton() const {
        return {contentX + contentW / 2 - 80, dropZoneY + dropZoneH / 2 + 20, 160, 32};
    }
    QRectF settingsPanel() const { return {contentX, settingsY, contentW, settingsH}; }
    float controlsY() const { return settingsY + (mode == 4 ? 40 : 6) * scale; }
    QRectF cell(int i, int count, float y, float h = 28) const {
        float w = (contentW - 16 - (count - 1) * 6) / count;
        return {contentX + 8 + i * (w + 6), y, w, h * scale};
    }
    QRectF batchSubMode(int i) const { return cell(i, 2, settingsY + 5 * scale); }
    QRectF rowsMinusBtn() const { return cell(0, 8, controlsY()); }
    QRectF rowsValueRect() const { return cell(1, 8, controlsY()); }
    QRectF rowsPlusBtn() const { return cell(2, 8, controlsY()); }
    QRectF colsMinusBtn() const { return cell(4, 8, controlsY()); }
    QRectF colsValueRect() const { return cell(5, 8, controlsY()); }
    QRectF colsPlusBtn() const { return cell(6, 8, controlsY()); }
    QRectF rowPresetBtn(int i) const { return cell(i, 12, controlsY() + 34 * scale, 24); }
    QRectF colPresetBtn(int i) const { return rowPresetBtn(i + 6); }
    QRectF gridModeToggle() const { return cell(0, 3, controlsY() + 66 * scale); }
    QRectF toggleBorderThickness() const { return cell(1, 3, controlsY() + 66 * scale); }
    QRectF borderControl(int i) const {
        auto r = cell(2, 3, controlsY() + 66 * scale);
        return {r.x() + i * r.width() / 3, r.y(), r.width() / 3, r.height()};
    }
    QRectF aspectBtn(int i) const { return cell(i, 6, controlsY()); }
    QRectF frameAction(int i) const { return cell(i, 4, controlsY()); }
    QRectF frameGridControl(int i) const { return cell(i, 8, controlsY() + 72 * scale); }
    QRectF framePreset(int i) const { return cell(i + 1, 6, controlsY() + 36 * scale); }
    QRectF batchOption(int i) const { return cell(i, 4, optionsY); }
    QRectF sourcePanel() const { return {contentX, sourceY, contentW, 104 * scale}; }
    QRectF sourceAction(int i) const {
        return {contentX + contentW - (4 - i) * 68 * scale, sourceY, 62 * scale, 26 * scale};
    }
    int visibleSources() const { return std::max(1, int((contentW - 56) / (66 * scale))); }
    QRectF sourceThumb(int i) const {
        return {contentX + 28 + i * 66 * scale, sourceY + 32 * scale, 60 * scale, 64 * scale};
    }
    QRectF sourceArrow(bool next) const {
        return {next ? contentX + contentW - 24 : contentX, sourceY + 48 * scale, 22, 30 * scale};
    }
    QRectF resultThumb(int i) const {
        return {contentX + 28 + i * 66 * scale, resultY, 60 * scale, 64 * scale};
    }
    QRectF resultPanel() const { return {contentX, resultY, contentW, 68 * scale}; }
    QRectF resultArrow(bool next) const {
        return {next ? contentX + contentW - 24 : contentX, resultY + 16 * scale, 22, 30 * scale};
    }
    QRectF toggleIncludeOriginal() const { return {contentX, assetSetY, contentW * .36f, assetSetH}; }
    QRectF assetSetPanel() const { return {contentX, assetSetY, contentW, assetSetH}; }
    QRectF assetNameInputBox() const {
        return {contentX + contentW * .39f, assetSetY, contentW * .4f, assetSetH};
    }
    QRectF action(int i) const { return cell(i, 3, actionRowY, 34); }
    QRectF btnDownloadZip() const { return action(1); }
    QRectF btnSendToNote() const { return action(2); }
    int controlAt(QPointF p, int) const {
        int t = modeTabAt(p);
        if (t >= 0)
            return t;
        for (int i = 0; i < 4; ++i)
            if (sourceAction(i).contains(p))
                return AddImages + i;
        if (sourceArrow(false).contains(p))
            return PreviousImages;
        if (sourceArrow(true).contains(p))
            return NextImages;
        for (int i = 0; i < visibleSources(); ++i)
            if (sourceThumb(i).contains(p))
                return SourceBase + i;
        if (mode != 0) {
            if (resultArrow(false).contains(p))
                return ResultsPrevious;
            if (resultArrow(true).contains(p))
                return ResultsNext;
            for (int i = 0; i < visibleSources(); ++i)
                if (resultThumb(i).contains(p))
                    return ResultBase + i;
        }
        if (mode >= 2 && toggleIncludeOriginal().contains(p))
            return ToggleIncludeOrig;
        if (assetNameInputBox().contains(p))
            return AssetNameField;
        for (int i = 0; i < 3; ++i)
            if (action(i).contains(p))
                return i == 0 ? ProcessImages : i == 1 ? DownloadZip : SendToNote;
        if (mode == 4) {
            for (int i = 0; i < 2; ++i)
                if (batchSubMode(i).contains(p))
                    return BatchCrop + i;
            for (int i = 0; i < 4; ++i)
                if (batchOption(i).contains(p))
                    return i == 0 ? Individual : i == 1 ? ApplyAll : i == 2 ? ResetCurrent : BorderMode;
        }
        if (effectiveMode == 3) {
            if (gridModeToggle().contains(p))
                return GridSubModeToggle;
            if (toggleBorderThickness().contains(p))
                return ToggleBorderThick;
            if (borderControl(0).contains(p))
                return BorderMinus;
            if (borderControl(2).contains(p))
                return BorderPlus;
            if (rowsMinusBtn().contains(p))
                return RowsMinus;
            if (rowsPlusBtn().contains(p))
                return RowsPlus;
            if (colsMinusBtn().contains(p))
                return ColsMinus;
            if (colsPlusBtn().contains(p))
                return ColsPlus;
            for (int i = 0; i < 12; ++i)
                if (rowPresetBtn(i).contains(p))
                    return PresetBase + i;
        }
        if (effectiveMode == 1)
            for (int i = 0; i < 6; ++i)
                if (aspectBtn(i).contains(p))
                    return AspectBase + i;
        if (effectiveMode == 2) {
            for (int i = 0; i < 4; ++i)
                if (frameAction(i).contains(p))
                    return FrameAdd + i;
            for (int i = 0; i < 5; ++i)
                if (framePreset(i).contains(p))
                    return FramePresetBase + i;
            for (int i = 0; i < 4; ++i)
                if (frameGridControl(i * 2).contains(p))
                    return FrameColsMinus + i;
        }
        return -1;
    }
};
} // namespace Canvas
