#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "NodeEntity.h"
#include "ImageInputSources.h"
#include "GalleryPreviewSize.h"
#include "rendering/ToggleAnimationManager.h"
#include <QRectF>
#include <array>
#include <algorithm>
#include <cstdlib>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

namespace Canvas {
// Geometry is shared by painting, pointer hit testing and preview gestures.
struct ImageInputLayout {
    float nodeW, nodeH, contentX{16}, contentW, contentY, scale;
    float tabsY, tabsH, dropZoneY, dropZoneH, settingsY, settingsH;
    float optionsY, optionsH, assetSetY, assetSetH, actionRowY, actionRowH, sourceY, resultY;
    float minimumSourceY, lowerSectionHeight, minLowerSectionHeight, maxLowerSectionHeight;
    int mode, effectiveMode;
    // Fullscreen editing (node docked "Full"): tabs on top, Input on the left, Output on the right,
    // the settings panel floats at the bottom and can be dragged by its title.
    bool fullscreen{false};
    QRectF fsTabs, fsLeft, fsRight, fsDrop, fsPanel, fsPanelHeader;
    bool gutter{false}; // grid gutter enabled: All edges is available
    bool polygonSelected{false}; // the selected frame is an N-gon: no grid splitting options
    bool modesCollapsed;
    float modesProgress;
    int sourceCount, resultCount, sourceOffset, resultOffset;
    float sourcePreviewSize,resultPreviewSize;
    std::vector<int> resultSlots;
    std::vector<std::pair<int,int>> resultHeaders;
    static constexpr float defaultLowerHeight = 530.f;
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
        SendToCanvas = 36,
        RotateLeft = 37,
        RotateRight = 38,
        FullscreenPanelDrag = 67, // drag handle of the floating settings panel (fullscreen editing)
        FullscreenToggle = 68,    // enter / leave fullscreen editing
        PreviewCopy = 69,
        FrameToolRect = 64,
        FrameToolPolygon = 65,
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
        SourceScroll = 50,
        ResultScroll = 51,
        PreviewSettingsDivider = 52,
        ProcessBatchOutput = 53,
        OpenZipFolder = 54,
        EmbedImages = 55,
        CopyImage = 66,
        PreviewPrevious = 56,
        PreviewNext = 57,
        ToggleModes = 58,
        GridPresetsMenu = 59,
        InputPreviewMinus = 60, InputPreviewPlus = 61,
        OutputPreviewMinus = 62, OutputPreviewPlus = 63,
        PresetBase = 100,
        AspectBase = 120,
        FramePresetBase = 140,
        SourceBase = 1000,
        ResultBase = 2000,
        ResultActionBase = 3000 // 3000 + visible * 3 + (0 download, 1 copy, 2 detach to canvas)
    };
    static constexpr std::array<std::pair<int, int>, 12> grids{
        {{1, 1}, {1, 2}, {2, 1}, {2, 2}, {3, 3}, {3, 4}, {4, 3}, {4, 4}, {4, 5}, {5, 4}, {5, 5}, {0, 0}}};
    static constexpr std::array<std::pair<int,int>,3> quickGrids{{{1,2},{1,3},{1,4}}};
    explicit ImageInputLayout(const NodeEntity &node) {
        nodeW = node.getBounds().width;
        nodeH = node.getBounds().height;
        contentW = nodeW - 32;
        contentY = node.getHeaderHeight() + 10;
        scale = std::clamp(nodeW / 600.f, .85f, 1.15f);
        sourcePreviewSize=GalleryPreviewSize::get(node,false,72)*scale;
        resultPreviewSize=GalleryPreviewSize::get(node,true,72)*scale;
        fullscreen = node.isHosted() && node.dockSlot() == DockSlot::Full;
        mode = node.getImageInputMode();
        effectiveMode = mode == 4 ? (node.getBatchSubMode() == 0 ? 1 : 3) : mode;
        gutter = node.isBorderThicknessEnabled();
        if (effectiveMode == 2) {
            const auto frames = node.getFrameItems();
            const int selected = node.getSelectedFrameIndex();
            polygonSelected = selected >= 0 && selected < int(frames.size()) && !frames[selected].polygon.empty();
        }
        tabsY = contentY;
        modesCollapsed=node.getProperty("input_modes_collapsed","1")=="1"; // text-only tabs unless the user expanded the icon panel
        modesProgress=Rendering::ToggleAnimationManager::instance().progress(node.getId(),9200,!modesCollapsed);
        tabsH = 38+72*modesProgress;
        settingsH = mode == 0 ? 0 : (effectiveMode == 1 ? 42 : effectiveMode == 2 ? 114 : 108) * scale;
        if (mode == 4)
            settingsH += 38 * scale;
        dropZoneY = tabsY + tabsH + 20;
        actionRowH = 34 * scale;
        actionRowY = nodeH - 16 - actionRowH;
        assetSetH = 32 * scale;
        const auto sourceTopOffset = mode >= 1 && mode <= 3
                                         ? settingsH + 8 + assetSetH + 8
                                         : mode == 0 ? assetSetH + 8 : 170 + 44 + assetSetH + 8;
        minLowerSectionHeight = actionRowH + 8 + sourceTopOffset + 200; // input/output panels stay at least 200 high
        maxLowerSectionHeight = std::max(
            minLowerSectionHeight, nodeH - 16 - dropZoneY - 10 - 160);
        const auto savedLowerHeight =
            std::strtof(node.getProperty("input_lower_height", "0").c_str(), nullptr);
        lowerSectionHeight = std::clamp(
            savedLowerHeight > 0 ? savedLowerHeight : nodeH * .5f - 16,
            minLowerSectionHeight, maxLowerSectionHeight);
        // The lower section has one shared persisted height. Node resizing is absorbed by the preview.
        settingsY = nodeH - 16 - lowerSectionHeight;
        optionsY = settingsY + 170;
        optionsH = mode == 4 ? 36 * scale : 0;
        if (mode >= 1 && mode <= 3)
            assetSetY = settingsY + settingsH + 8;
        else
            assetSetY = mode == 0 ? settingsY : optionsY + 44;
        minimumSourceY = assetSetY + assetSetH + 8;
        sourceY = minimumSourceY;
        resultY = sourceY;
        dropZoneH = std::max(70.f, settingsY - 10 - dropZoneY);
        if (fullscreen) {
            const float headerH = node.getHeaderHeight(), m = 10.f, sideW = 236.f, headerBar = 28.f;
            const float tabsW = std::min(600.f, nodeW - 40.f);
            fsTabs = QRectF((nodeW - tabsW) / 2, headerH + 8.f, tabsW, 44.f);
            const float top = float(fsTabs.bottom()) + 8.f;
            fsLeft = QRectF(m, top, sideW, nodeH - top - m);
            fsRight = mode == 0 ? QRectF() : QRectF(nodeW - m - sideW, top, sideW, nodeH - top - m);
            const float dropRight = mode == 0 ? nodeW - m : float(fsRight.left()) - m;
            fsDrop = QRectF(fsLeft.right() + m, top, std::max(120.f, dropRight - float(fsLeft.right()) - m), nodeH - top - m);
            // Floating settings panel: title bar, settings, asset row, action row.
            const float pw = std::max(420.f, std::min(620.f, float(fsDrop.width()) - 20.f));
            const float relSettings = headerBar + 4.f;
            const float relOptions = relSettings + 170.f;
            const float relAsset = mode >= 1 && mode <= 3 ? relSettings + settingsH + 8.f
                                   : mode == 0           ? relSettings
                                                         : relOptions + 44.f;
            const float relAction = relAsset + assetSetH + 8.f;
            const float panelH = relAction + actionRowH + 10.f;
            const auto savedX = QString::fromStdString(node.getProperty("fs_panel_x")), savedY = QString::fromStdString(node.getProperty("fs_panel_y"));
            const float px = std::clamp(savedX.isEmpty() ? float(fsDrop.center().x()) - pw / 2 : savedX.toFloat(), 0.f, std::max(0.f, nodeW - pw));
            const float py = std::clamp(savedY.isEmpty() ? nodeH - m - panelH : savedY.toFloat(), headerH, std::max(headerH, nodeH - panelH));
            fsPanel = {px, py, pw, panelH};
            fsPanelHeader = {px, py, pw, headerBar};
            contentX = px;
            contentW = pw;
            settingsY = py + relSettings;
            optionsY = py + relOptions;
            assetSetY = py + relAsset;
            actionRowY = py + relAction;
            sourceY = py;
            resultY = py;
        }
        sourceCount = int(node.getBatchFiles().size());
        if (!sourceCount && !node.getImagePathA().empty())
            sourceCount = 1;
        resultCount = int(node.getGeneratedSlicePaths().size());
        if(mode>=2 && resultCount>0) {
            const auto groups=QJsonDocument::fromJson(QByteArray::fromStdString(node.getProperty("input_result_groups","[]"))).array();
            for(const auto& value:groups) {
                const auto group=value.toObject();
                const int start=group["start"].toInt(),count=group["count"].toInt();
                if(count<=0||start<0||start+count>resultCount)continue;
                while(resultSlots.size()%columns(true))resultSlots.push_back(-1);
                resultHeaders.push_back({int(resultSlots.size()),group["source"].toInt()});
                for(int i=0;i<count;++i)resultSlots.push_back(start+i);
            }
            if(!resultSlots.empty())resultCount=int(resultSlots.size());
        }
        sourceOffset = firstIndex(false, std::atoi(node.getProperty("input_page", "0").c_str()));
        resultOffset = firstIndex(true, std::atoi(node.getProperty("input_result_page", "0").c_str()));
    }
    QRectF modeTab(int i) const {
        if (fullscreen) {
            const float gap = 6, w = (fsTabs.width() - 16 - 4 * gap) / 5;
            return {fsTabs.x() + 8 + i * (w + gap), fsTabs.y() + 7, w, fsTabs.height() - 14};
        }
        float w = (contentW - 24) / 5;
        return {contentX + i * (w + 6), tabsY, w, tabsH};
    }
    QRectF modesToggle() const {return fullscreen ? QRectF() : QRectF(contentX+contentW/2-16,tabsY+tabsH+1,32,18);}
    int modeTabAt(QPointF p) const {
        for (int i = 0; i < 5; ++i)
            if (modeTab(i).contains(p))
                return i;
        return -1;
    }
    static int tabIndexToMode(int i) { return std::clamp(i, 0, 4); }
    static int modeToTabIndex(int i) { return std::clamp(i, 0, 4); }
    QRectF dropZone() const { return fullscreen ? fsDrop : QRectF(contentX, dropZoneY, contentW, dropZoneH); }
    static constexpr std::array<int, 4> previewActionOrder{PreviewCopy, RotateLeft, RotateRight, FullscreenToggle};
    int previewActionCount() const { return sourceCount > 0 ? 4 : 1; }
    QRectF previewActionPill() const {
        const float width = 7.f + 23.f * previewActionCount();
        return {dropZone().right() - width - 6.f, dropZone().top() + 6.f, width, 26.f};
    }
    QRectF previewActionButton(int control) const {
        const auto it = std::find(previewActionOrder.begin(), previewActionOrder.end(), control);
        if (it == previewActionOrder.end() || (sourceCount == 0 && control != FullscreenToggle)) return {};
        const int column = sourceCount > 0 ? int(it - previewActionOrder.begin()) : 0;
        const auto pill = previewActionPill();
        return {pill.left() + 4.f + 23.f * column, pill.top() + 3.f, 22.f, 20.f};
    }
    bool previewActionsHovered(const QPointF& point) const {
        return dropZone().contains(point) && (!fullscreen || !fsPanel.contains(point));
    }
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
        return {dropZone().center().x() - 80, dropZone().center().y() + 20, 160, 32};
    }
    QRectF settingsPanel() const { return {contentX, settingsY, contentW, settingsH}; }
    float controlsY() const { return settingsY + (mode == 4 ? 40 : 6) * scale; }
    QRectF cell(int i, int count, float y, float h = 28) const {
        float w = (contentW - 16 - (count - 1) * 6) / count;
        return {contentX + 8 + i * (w + 6), y, w, h * scale};
    }
    QRectF batchSubMode(int i) const { return cell(i, 2, settingsY + 5 * scale); }
    QRectF gridStepper(int column,int row) const {
        const float width=(contentW-22)*.4f/3;
        return {contentX+8+column*width,controlsY()+row*32*scale,width-3,28*scale};
    }
    QRectF rowsMinusBtn() const { return gridStepper(0,1); }
    QRectF rowsValueRect() const { return gridStepper(1,1); }
    QRectF rowsPlusBtn() const { return gridStepper(2,1); }
    QRectF colsMinusBtn() const { return gridStepper(0,0); }
    QRectF colsValueRect() const { return gridStepper(1,0); }
    QRectF colsPlusBtn() const { return gridStepper(2,0); }
    QRectF gridPresetsMenu() const {
        const float left=contentX+14+(contentW-22)*.4f;
        return {left,controlsY()+32*scale,contentX+contentW-8-left,28*scale};
    }
    QRectF rowPresetBtn(int i) const {
        if(i<0||i>=3)return {};
        const auto area=gridPresetsMenu();const auto width=(area.width()-12)/3;
        return {area.x()+i*(width+6),controlsY(),width,28*scale};
    }
    QRectF colPresetBtn(int i) const { return rowPresetBtn(i + 6); }
    QRectF gridModeToggle() const { return {}; }
    QRectF toggleBorderThickness() const { return cell(0, 3, controlsY() + 66 * scale); }
    QRectF allEdgesButton() const { return cell(1, 3, controlsY() + 66 * scale); }
    QRectF borderControl(int i) const {
        auto r = cell(2, 3, controlsY() + 66 * scale);
        return {r.x() + i * r.width() / 3, r.y(), r.width() / 3, r.height()};
    }
    QRectF aspectBtn(int i) const { return cell(i, 6, controlsY()); }
    QRectF frameToolButton(int i) const { return cell(i, 6, controlsY()); }
    QRectF frameAction(int i) const { return cell(i + 2, 6, controlsY()); }
    QRectF frameGridControl(int i) const { return cell(i, 8, controlsY() + 72 * scale); }
    QRectF framePreset(int i) const { return cell(i + 1, 6, controlsY() + 36 * scale); }
    QRectF batchOption(int i) const { return cell(i, 3, optionsY); }
    QRectF previewSettingsDivider() const { return fullscreen ? QRectF() : QRectF(contentX, settingsY - 10, contentW, 10); }
    QRectF sourcePanel() const {
        if (fullscreen)
            return fsLeft;
        return {contentX, sourceY, mode == 0 ? contentW : (contentW - 12) / 2, actionRowY - 8 - sourceY};
    }
    QRectF resultPanel() const {
        if (fullscreen)
            return fsRight;
        const auto r = sourcePanel();
        return {r.right() + 12, r.y(), r.width(), r.height()};
    }
    QRectF outputIncludeToggle() const {
        const auto r = resultPanel();
        const auto available = r.width() - 16 - 60;
        const auto width = mode == 4 ? (available - 6) / 2 : available;
        return {r.x() + 8, r.y() + 28, width, 26};
    }
    QRectF processBatchOutput() const {
        const auto toggle = outputIncludeToggle();
        return mode == 4 ? QRectF(toggle.right() + 6, toggle.y(), toggle.width(), toggle.height()) : QRectF();
    }
    // Left to right: detach/embed, add, copy selected, paste, clear, remove, then the thumbnail size buttons.
    static constexpr std::array<int, 6> sourceActionOrder{EmbedImages, AddImages, CopyImage, PasteImages, ClearImages, RemoveImage};
    QRectF sourceAction(int i) const {
        const auto r = sourcePanel();
        const auto w = (r.width() - 16 - 7 * 4) / 8;
        return {r.x() + 8 + i * (w + 4), r.y() + 28, w, 26};
    }
    QRectF addTile() const {return sourceThumb(sourceCount-sourceOffset);}
    QRectF previewSizeButton(bool output,bool plus)const {
        const auto r=output?resultPanel():sourcePanel();
        if(output)return {r.right()-8-(plus?26:56),r.y()+28,26,26};
        const auto slot=sourceAction(plus?7:6);
        return slot;
    }
    QRectF sourceClose(int visible) const {const auto r=sourceThumb(visible);return {r.right()-16,r.top()+2,14,14};}
    QRectF previewArrow(bool next) const {
        const auto r=dropZone();return {next?r.right()-36:r.left()+8,r.center().y()-18,28,36};
    }
    QRectF gridViewport(bool result) const {
        return (result ? resultPanel() : sourcePanel()).adjusted(8, 62, -26, -8);
    }
    // Card height for a card of width w. Fullscreen lists are one column of landscape cards.
    float thumbHeight(bool result, float w) const {
        return fullscreen ? w * .62f + (result ? 22.f : 0.f) : result ? w + 22 : w * 76 / 72;
    }
    int columns(bool result = false) const {
        if (fullscreen)
            return 1;
        return std::max(1, int((gridViewport(result).width() + 6) / ((result?resultPreviewSize:sourcePreviewSize) + 6)));
    }
    int rows(bool result = false) const {
        const auto w=(gridViewport(result).width()-(columns(result)-1)*6)/columns(result);
        return std::max(1, int((gridViewport(result).height() + 6) / (thumbHeight(result, w) + 6)));
    }
    int visibleSources() const { return columns() * rows(); }
    int visibleResults() const { return columns(true) * rows(true); }
    // Rows that touch the viewport, including a last row that is cut off: those thumbnails are still drawn (clipped).
    int drawnRows(bool result) const {
        const auto w=(gridViewport(result).width()-(columns(result)-1)*6)/columns(result);
        return std::max(1, int(std::ceil(gridViewport(result).height() / (thumbHeight(result, w) + 6))));
    }
    int drawnSources() const { return columns() * drawnRows(false); }
    int drawnResults() const { return columns(true) * drawnRows(true); }
    int maxOffset(bool result) const {
        const int cols = columns(result), count = result ? resultCount : sourceCount+1;
        return std::max(0, (count + cols - 1) / cols - rows(result)) * cols;
    }
    int firstIndex(bool result, int stored) const {
        return std::clamp(stored / columns(result) * columns(result), 0, maxOffset(result));
    }
    QRectF gridThumb(int i, bool result) const {
        const auto r = gridViewport(result);
        const int cols = columns(result);
        const auto w = (r.width() - (cols - 1) * 6) / cols;
        const auto h=thumbHeight(result, w);
        return {r.x() + (i % cols) * (w + 6), r.y() + (i / cols) * (h + 6), w, h};
    }
    QRectF sourceThumb(int i) const { return gridThumb(i, false); }
    QRectF resultThumb(int i) const { return gridThumb(i, true); }
    int resultIndex(int slot) const {
        return resultSlots.empty()?slot:slot>=0&&slot<int(resultSlots.size())?resultSlots[slot]:-1;
    }
    bool resultFirstRow(int slot) const {
        for(const auto& header:resultHeaders)if(slot>=header.first&&slot<header.first+columns(true))return true;
        return false;
    }
    QRectF resultImageThumb(int visible) const {
        const auto rect=resultThumb(visible);
        return rect.adjusted(0,22,0,0);
    }
    // Download / copy / detach buttons, shown while the cursor is on an output thumbnail.
    QRectF resultAction(int visible,int k) const {
        const auto r=resultImageThumb(visible);
        return {r.right()-30,r.top()+8+k*22.f,22,20};
    }
    QRectF resultActionPill(int visible) const {const auto first=resultAction(visible,0);return {first.x()-2,first.y()-2,26,3*22.f+2};}
    QRectF resultCheckbox(int visible) const {const auto r=resultImageThumb(visible);return {r.left()+4,r.top()+4,12,12};}
    QRectF scrollArrow(bool result, bool next) const {
        const auto r = result ? resultPanel() : sourcePanel();
        return {r.right() - 22, next ? r.bottom() - 24 : r.y() + 62, 16, 16};
    }
    QRectF sourceArrow(bool) const { return {}; }
    QRectF resultArrow(bool) const { return {}; }
    QRectF scrollTrack(bool result) const {
        const auto a = scrollArrow(result, false), b = scrollArrow(result, true);
        return {a.x() + 4, a.bottom() + 4, 8, std::max(1., b.top() - a.bottom() - 8)};
    }
    QRectF scrollThumb(bool result) const {
        const auto track = scrollTrack(result);
        const int count = result ? resultCount : sourceCount;
        const int visible = result ? visibleResults() : visibleSources();
        const auto h = std::min(track.height(), std::max(18., track.height() * visible / std::max(1, count)));
        const auto y = maxOffset(result)
                           ? (track.height() - h) * (result ? resultOffset : sourceOffset) / maxOffset(result)
                           : 0.;
        return {track.x(), track.y() + y, track.width(), h};
    }
    QRectF toggleIncludeOriginal() const { return {contentX, assetSetY, contentW * .36f, assetSetH}; }
    QRectF assetSetPanel() const { return {contentX, assetSetY, contentW, assetSetH}; }
    QRectF assetNameInputBox() const {
        return mode == 0 ? QRectF(contentX + contentW * .39f, assetSetY, contentW * .4f, assetSetH)
                         : QRectF(contentX, assetSetY, contentW * .79f, assetSetH);
    }
    QRectF action(int i) const { return cell(i, 3, actionRowY, 34); }
    QRectF btnDownloadZip() const { return action(1).adjusted(0,0,-actionRowH-4,0); }
    QRectF btnZipFolder() const { const auto r=action(1);return {r.right()-actionRowH,r.top(),actionRowH,r.height()}; }
    // The last action cell holds two icon buttons: send to a Note node, send to the canvas without a node.
    QRectF btnSendToNote() const { const auto r=action(2);return {r.x(),r.y(),(r.width()-4)/2,r.height()}; }
    QRectF btnSendToCanvas() const { const auto r=action(2);const auto w=(r.width()-4)/2;return {r.right()-w,r.y(),w,r.height()}; }
    int controlAt(QPointF p, int) const {
        if (fullscreen && fsPanelHeader.contains(p))
            return FullscreenPanelDrag;
        if (previewActionsHovered(p)) {
            for (const int control : previewActionOrder)
                if (previewActionButton(control).contains(p)) return control;
        }
        for(int i=0;i<4;++i)
            if((i<2||mode!=0)&&previewSizeButton(i>=2,i%2).contains(p))return InputPreviewMinus+i;
        if(modesToggle().contains(p))return ToggleModes;
        if(sourceCount>1){
            if(previewArrow(false).contains(p))return PreviewPrevious;
            if(previewArrow(true).contains(p))return PreviewNext;
        }
        if(sourceCount==0 && dropZone().contains(p) && !(fullscreen && fsPanel.contains(p)))return BrowseBtn;
        int t = modeTabAt(p);
        if (t >= 0)
            return t;
        if (previewSettingsDivider().contains(p))
            return PreviewSettingsDivider;
        for (int i = 0; i < int(sourceActionOrder.size()); ++i)
            if (sourceAction(i).contains(p))
                return sourceActionOrder[i];
        if(sourceCount-sourceOffset>=0&&sourceCount-sourceOffset<drawnSources()&&addTile().contains(p)&&gridViewport(false).contains(p))return AddImages;
        if (sourceArrow(false).contains(p))
            return PreviousImages;
        if (sourceArrow(true).contains(p))
            return NextImages;
        if (sourceCount > visibleSources() && scrollTrack(false).contains(p))
            return SourceScroll;
        for (int i = 0; i < drawnSources() && sourceOffset + i < sourceCount; ++i)
            if (sourceThumb(i).contains(p) && gridViewport(false).contains(p))
                return SourceBase + i;
        if (mode != 0) {
            if (outputIncludeToggle().contains(p))
                return ToggleIncludeOrig;
            if (processBatchOutput().contains(p))
                return ProcessBatchOutput;
            if (resultCount > visibleResults() && scrollTrack(true).contains(p))
                return ResultScroll;
            if (resultArrow(false).contains(p))
                return ResultsPrevious;
            if (resultArrow(true).contains(p))
                return ResultsNext;
            for (int i = 0; i < drawnResults() && resultOffset + i < resultCount; ++i)
                if (resultIndex(resultOffset+i)>=0 && gridViewport(true).contains(p))
                    for (int k = 0; k < 3; ++k)
                        if (resultAction(i,k).contains(p))
                            return ResultActionBase + i * 3 + k;
            for (int i = 0; i < drawnResults() && resultOffset + i < resultCount; ++i)
                if (resultIndex(resultOffset+i)>=0 && resultImageThumb(i).contains(p) && gridViewport(true).contains(p))
                    return ResultBase + i;
        }
        if (assetNameInputBox().contains(p))
            return AssetNameField;
        if(btnZipFolder().contains(p))return OpenZipFolder;
        if(btnSendToNote().contains(p))return SendToNote;
        if(btnSendToCanvas().contains(p))return SendToCanvas;
        for (int i = 0; i < 2; ++i)
            if (action(i).contains(p))
                return i == 0 ? ProcessImages : DownloadZip;
        if (mode == 4) {
            for (int i = 0; i < 2; ++i)
                if (batchSubMode(i).contains(p))
                    return BatchCrop + i;
            for (int i = 0; i < 3; ++i)
                if (batchOption(i).contains(p))
                    return i == 0 ? Individual : i == 1 ? ApplyAll : ResetCurrent;
        }
        if (effectiveMode == 3) {
            if (gridModeToggle().contains(p))
                return GridSubModeToggle;
            if (toggleBorderThickness().contains(p))
                return ToggleBorderThick;
            if (gutter && allEdgesButton().contains(p))
                return BorderMode;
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
            if(gridPresetsMenu().contains(p))return GridPresetsMenu;
            for (int i = 0; i < 3; ++i)
                if (rowPresetBtn(i).contains(p))
                    return PresetBase + i;
        }
        if (effectiveMode == 1)
            for (int i = 0; i < 6; ++i)
                if (aspectBtn(i).contains(p))
                    return AspectBase + i;
        if (effectiveMode == 2) {
            for (int i = 0; i < 2; ++i)
                if (frameToolButton(i).contains(p))
                    return FrameToolRect + i;
            for (int i = 0; i < 4; ++i)
                if (frameAction(i).contains(p))
                    return FrameAdd + i;
            if (!polygonSelected) {
                for (int i = 0; i < 5; ++i)
                    if (framePreset(i).contains(p))
                        return FramePresetBase + i;
                for (int i = 0; i < 4; ++i)
                    if (frameGridControl(i * 2).contains(p))
                        return FrameColsMinus + i;
            }
        }
        return -1;
    }
};
} // namespace Canvas
