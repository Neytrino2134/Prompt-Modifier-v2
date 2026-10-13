#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "NodeEntity.h"
#include <QRectF>
#include <vector>
#include <algorithm>

namespace Canvas {

// Structured layout geometry for ImageInput node
struct ImageInputLayout {
    float nodeW;
    float nodeH;
    float contentX;
    float contentW;
    float contentY;
    float scale;

    // Top mode tabs
    float tabsY;
    float tabsH;

    // Image/Drop zone
    float dropZoneY;
    float dropZoneH;

    // Settings panel (Grid / Crop / Frames / Batch)
    float settingsY;
    float settingsH;

    // Options row (2 Toggles: Include Original, Border thickness)
    float optionsY;
    float optionsH;

    // Asset Set row & Action buttons
    float assetSetY;
    float assetSetH;
    float actionRowY;
    float actionRowH;

    explicit ImageInputLayout(const NodeEntity& node) {
        nodeW = node.getBounds().width;
        nodeH = node.getBounds().height;
        contentX = 16.0f;
        contentW = nodeW - 32.0f;
        contentY = node.getHeaderHeight() + 10.0f;

        scale = std::clamp(nodeW / 480.0f, 0.85f, 1.25f);

        // 1. Top Mode Tabs: 4 large cards
        tabsY = contentY;
        tabsH = 50.0f * scale;

        int curMode = node.getImageInputMode();

        // 5. Asset Actions at bottom
        actionRowH = 42.0f * scale;
        actionRowY = nodeH - 18.0f - actionRowH;

        // 4. Asset Set row
        assetSetH = 34.0f * scale;
        assetSetY = actionRowY - 8.0f - assetSetH;

        // 3. Options row (2 large toggle cards)
        optionsH = 54.0f * scale;
        optionsY = assetSetY - 10.0f - optionsH;

        // 2. Settings Panel (depending on mode)
        if (curMode == 3) {
            // Multiple Grid
            settingsH = 100.0f * scale;
        } else if (curMode == 2) {
            // Multiple Frames
            settingsH = 80.0f * scale;
        } else if (curMode == 4) {
            // Batch
            settingsH = 68.0f * scale;
        } else {
            // Single Image (0) or Single Crop (1)
            settingsH = 40.0f * scale;
        }
        settingsY = optionsY - 10.0f - settingsH;

        // Drop zone takes remaining space between tabs and settings
        dropZoneY = tabsY + tabsH + 10.0f;
        dropZoneH = std::max(120.0f, settingsY - 10.0f - dropZoneY);
    }

    // --- Mode Tabs (4 cards) ---
    // 0: Single Image, 1: Multiple Frames (mode 2), 2: Multiple Grid (mode 3), 3: Batch (mode 4)
    QRectF modeTab(int index) const {
        float gap = 6.0f * scale;
        float totalW = contentW;
        float cardW = (totalW - gap * 3.0f) / 4.0f;
        return {contentX + index * (cardW + gap), tabsY, cardW, tabsH};
    }

    int modeTabAt(QPointF pt) const {
        for (int i = 0; i < 4; ++i) {
            if (modeTab(i).contains(pt)) return i;
        }
        return -1;
    }

    // Map tab index (0..3) to ImageInputMode
    static int tabIndexToMode(int tabIdx) {
        switch (tabIdx) {
            case 0: return 0; // Single Image (or 1 if crop enabled)
            case 1: return 2; // Multiple Frames
            case 2: return 3; // Multiple Grid
            case 3: return 4; // Batch
            default: return 0;
        }
    }

    static int modeToTabIndex(int mode) {
        switch (mode) {
            case 0:
            case 1: return 0;
            case 2: return 1;
            case 3: return 2;
            case 4: return 3;
            default: return 0;
        }
    }

    // --- Drop Zone ---
    QRectF dropZone() const {
        return {contentX, dropZoneY, contentW, dropZoneH};
    }

    QRectF browseButton() const {
        float btnW = std::min(180.0f * scale, contentW - 40.0f);
        float btnH = 36.0f * scale;
        return {contentX + (contentW - btnW) * 0.5f, dropZoneY + dropZoneH * 0.5f - 8.0f, btnW, btnH};
    }

    // --- Settings Panel: Grid Settings ---
    QRectF settingsPanel() const {
        return {contentX, settingsY, contentW, settingsH};
    }

    // Grid Steppers & Presets
    QRectF gridLeftCol() const {
        float halfW = (contentW - 10.0f) * 0.5f;
        return {contentX + 8.0f, settingsY + 30.0f * scale, halfW - 8.0f, settingsH - 36.0f * scale};
    }

    QRectF gridRightCol() const {
        float halfW = (contentW - 10.0f) * 0.5f;
        return {contentX + halfW + 6.0f, settingsY + 30.0f * scale, halfW - 8.0f, settingsH - 36.0f * scale};
    }

    // Steppers inside Grid Settings
    // Rows (Y)
    QRectF rowsMinusBtn() const {
        QRectF l = gridLeftCol();
        return {l.right() - 66.0f, l.top() + 2.0f, 20.0f, 22.0f};
    }
    QRectF rowsValueRect() const {
        QRectF l = gridLeftCol();
        return {l.right() - 44.0f, l.top() + 2.0f, 22.0f, 22.0f};
    }
    QRectF rowsPlusBtn() const {
        QRectF l = gridLeftCol();
        return {l.right() - 20.0f, l.top() + 2.0f, 20.0f, 22.0f};
    }

    // Columns (X)
    QRectF colsMinusBtn() const {
        QRectF r = gridRightCol();
        return {r.right() - 66.0f, r.top() + 2.0f, 20.0f, 22.0f};
    }
    QRectF colsValueRect() const {
        QRectF r = gridRightCol();
        return {r.right() - 44.0f, r.top() + 2.0f, 22.0f, 22.0f};
    }
    QRectF colsPlusBtn() const {
        QRectF r = gridRightCol();
        return {r.right() - 20.0f, r.top() + 2.0f, 20.0f, 22.0f};
    }

    // Quick presets under Rows / Cols
    // Left presets: 1x1, 1x2, 2x1, 2x2, 3x3, 4x4
    QRectF rowPresetBtn(int idx) const {
        QRectF l = gridLeftCol();
        float pw = (l.width() - 5.0f * 3.0f) / 6.0f;
        return {l.left() + idx * (pw + 3.0f), l.top() + 28.0f * scale, pw, 22.0f};
    }

    // Right presets: 2x3, 3x4, 4x3, 4x5, 5x5, Reset
    QRectF colPresetBtn(int idx) const {
        QRectF r = gridRightCol();
        float pw = (r.width() - 5.0f * 3.0f) / 6.0f;
        return {r.left() + idx * (pw + 3.0f), r.top() + 28.0f * scale, pw, 22.0f};
    }

    // Sub-toggle pill on the right of header: [Grid] [Custom]
    QRectF gridModeToggle() const {
        return {contentX + contentW - 120.0f, settingsY + 6.0f, 112.0f, 20.0f};
    }

    // --- Options Row (2 Toggle Cards) ---
    // Toggle 1: Include Original
    QRectF toggleIncludeOriginal() const {
        float cardW = (contentW - 10.0f) * 0.5f;
        return {contentX, optionsY, cardW, optionsH};
    }

    // Toggle 2: Border Thickness
    QRectF toggleBorderThickness() const {
        float cardW = (contentW - 10.0f) * 0.5f;
        return {contentX + cardW + 10.0f, optionsY, cardW, optionsH};
    }

    // --- Asset Set Row ---
    QRectF assetSetPanel() const {
        return {contentX, assetSetY, contentW, assetSetH};
    }

    QRectF assetNameInputBox() const {
        float boxW = 140.0f * scale;
        return {contentX + contentW - boxW - 8.0f, assetSetY + 5.0f, boxW, assetSetH - 10.0f};
    }

    // --- Bottom Action Buttons ---
    // Left: Download All (ZIP)
    QRectF btnDownloadZip() const {
        float btnW = (contentW - 12.0f) * 0.5f;
        return {contentX, actionRowY, btnW, actionRowH};
    }

    // Right: Send to Note
    QRectF btnSendToNote() const {
        float btnW = (contentW - 12.0f) * 0.5f;
        return {contentX + btnW + 12.0f, actionRowY, btnW, actionRowH};
    }

    // Control IDs for hit testing and hover
    enum ControlId {
        TabSingle = 0,
        TabFrames = 1,
        TabGrid = 2,
        TabBatch = 3,
        BrowseBtn = 4,
        RowsMinus = 5,
        RowsPlus = 6,
        ColsMinus = 7,
        ColsPlus = 8,
        ToggleIncludeOrig = 9,
        ToggleBorderThick = 10,
        GridSubModeToggle = 11,
        AssetNameField = 12,
        DownloadZip = 13,
        SendToNote = 14,
        PresetBase = 100 // 100..105 for row presets, 106..111 for col presets
    };

    int controlAt(QPointF pt, int curMode) const {
        // Mode Tabs
        int t = modeTabAt(pt);
        if (t >= 0) return t;

        // Options toggles
        if (toggleIncludeOriginal().contains(pt)) return ToggleIncludeOrig;
        if (toggleBorderThickness().contains(pt)) return ToggleBorderThick;

        // Asset actions
        if (btnDownloadZip().contains(pt)) return DownloadZip;
        if (btnSendToNote().contains(pt)) return SendToNote;
        if (assetNameInputBox().contains(pt)) return AssetNameField;

        // Grid mode controls
        if (curMode == 3) {
            if (gridModeToggle().contains(pt)) return GridSubModeToggle;
            if (rowsMinusBtn().contains(pt)) return RowsMinus;
            if (rowsPlusBtn().contains(pt)) return RowsPlus;
            if (colsMinusBtn().contains(pt)) return ColsMinus;
            if (colsPlusBtn().contains(pt)) return ColsPlus;
            for (int i = 0; i < 6; ++i) {
                if (rowPresetBtn(i).contains(pt)) return PresetBase + i;
                if (colPresetBtn(i).contains(pt)) return PresetBase + 6 + i;
            }
        }

        return -1;
    }
};

} // namespace Canvas
