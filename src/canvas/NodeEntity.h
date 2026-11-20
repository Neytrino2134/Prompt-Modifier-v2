#pragma once
#include "NodeKind.h"
#include "NodeHeaderLayout.h"
#include "NodeHosting.h"

#include "CanvasEntity.h"
#include "NodePort.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <QRectF>
#include <QString>

namespace Canvas {

class NodeEntity : public CanvasEntity {
  public:
    NodeEntity(EntityId id, NodeKind kind, const std::string &title, const Rect &bounds,
               const DirectX::XMFLOAT4 &headerColor = {0.15f, 0.45f, 0.85f, 1.0f});

    NodeKind getKind() const {
        return m_kind;
    }
    void setKind(NodeKind kind) {
        m_kind = kind;
    }

    const std::string &getSubtitle() const {
        return m_subtitle;
    }
    void setSubtitle(const std::string &sub) {
        m_subtitle = sub;
    }

    const DirectX::XMFLOAT4 &getHeaderColor() const {
        return m_headerColor;
    }
    void setHeaderColor(const DirectX::XMFLOAT4 &col) {
        m_headerColor = col;
    }

    void setBounds(const Rect &bounds) override;
    void setSize(float w, float h) override;
    // Smallest size the resize grip allows (also the minimum of a mini-app window).
    Point2D minimumSize() const;

    float getHeaderHeight() const {
        if(NodePresentation::simple() && !m_isCollapsed && m_kind!=NodeKind::RerouteDot)
            return std::min(m_bounds.height*.4f,std::max(64.f,36.f*NodePresentation::titleScale()));
        return m_kind==NodeKind::RerouteDot ? m_headerHeight : NodeHeaderLayout(m_bounds.width, headerHostControls()).height();
    }
    void setHeaderHeight(float h) {
        m_headerHeight = h;
        updatePortLayout();
        markDirty();
    }

    bool isHeaderHidden() const { return m_headerHidden; }
    void setHeaderHidden(bool hidden) {
        if (m_headerHidden==hidden) return;
        m_headerHidden=hidden; updatePortLayout(); markDirty();
    }

    bool isCollapsed() const {
        return m_isCollapsed;
    }
    void setCollapsed(bool col);

    bool isPinned() const {
        return m_isPinned;
    }
    void setPinned(bool pin) {
        m_isPinned = pin;
        markDirty();
    }

    // Docked into a canvas panel or detached into a window; the canvas shows a ghost card.
    bool isHosted() const { return m_dockSlot != DockSlot::None || m_inWindow; }
    DockSlot dockSlot() const { return m_dockSlot; }
    bool isInWindow() const { return m_inWindow; }
    // Extra header buttons: window size/halves in a mini-app window, positioning in a dock panel.
    // A plain canvas node gets the dock-to-left/right-half pair.
    int headerHostControls() const {
        const int count = m_inWindow ? 3 : m_dockSlot != DockSlot::None ? 6 : m_kind == NodeKind::RerouteDot ? 0 : 3;
        return count | (getProperty("header_tools_hidden", "1") == "1" ? 0x100 : 0); // tools are collapsed unless the user expanded them
    }
    // Command behind host button `index`: window 0..2, dock panel NodeHeaderLayout::dockOrder, canvas 2/3 (halves).
    int hostCommand(int index) const {
        return m_inWindow ? index : m_dockSlot != DockSlot::None ? NodeHeaderLayout::dockOrder[index] : (index == 0 ? 2 : index == 1 ? 5 : 3);
    }
    // Canvas position and size the node returns to; its x/y is also the ghost's position.
    const Rect &restoreBounds() const { return m_restoreBounds; }
    void setGhostPosition(float x, float y) { m_restoreBounds.x = x; m_restoreBounds.y = y; }
    Rect ghostBounds() const;
    void setHosting(DockSlot slot, bool inWindow, const Rect &restore) {
        m_dockSlot = slot; m_inWindow = inWindow; m_restoreBounds = restore; markDirty();
    }
    void clearHosting() { m_dockSlot = DockSlot::None; m_inWindow = false; markDirty(); }

    bool isResizeGripHovered() const {
        return m_isResizeGripHovered;
    }
    int getHoveredEditorControl() const {return m_hoveredEditorControl;}
    void setHoveredEditorControl(int control) {if(m_hoveredEditorControl!=control){m_hoveredEditorControl=control;markDirty();}}
    void setResizeGripHovered(bool hovered) {
        if (m_isResizeGripHovered != hovered) {
            m_isResizeGripHovered = hovered;
            markDirty();
        }
    }

    bool isTextEditing() const {
        return m_isTextEditing;
    }
    void setTextEditing(bool editing) {
        if (m_isTextEditing != editing) {
            m_isTextEditing = editing;
            markDirty();
        }
    }

    // Port management
    void addInputPort(const std::string &portId, const std::string &name, PortDataType type);
    void clearInputPorts(){m_inputPorts.clear();updatePortLayout();markDirty();}
    void addOutputPort(const std::string &portId, const std::string &name, PortDataType type);

    const std::vector<NodePort> &getInputPorts() const {
        return m_inputPorts;
    }
    const std::vector<NodePort> &getOutputPorts() const {
        return m_outputPorts;
    }

    NodePort *findPort(const std::string &portId);
    const NodePort *findPort(const std::string &portId) const;

    Point2D getPortWorldPosition(const std::string &portId) const;
    const NodePort *hitTestPort(float worldX, float worldY, float hitRadius = 18.0f) const;
    // AI Image Editor shows one input image port (A or B by the active tab) and one image output (single or sequence).
    bool isPortHidden(const NodePort &port) const;

    // Node content state & data storage
    const std::string &getContentText() const {
        return m_contentText;
    }
    void setContentText(const std::string &text) {
        if (m_contentText != text) {
            m_contentText = text;
            markDirty();
        }
    }

    const std::string &getImagePathA() const {
        return m_imagePathA;
    }
    void setImagePathA(const std::string &path);

    const std::string &getImagePathB() const {
        return m_imagePathB;
    }
    void setImagePathB(const std::string &path) {
        if (m_imagePathB != path) {
            m_imagePathB = path;
            markDirty();
        }
    }

    const std::string &getOutputImagePath() const {
        return m_outputImagePath;
    }
    void setOutputImagePath(const std::string &path);
    void syncVisualOutputType();

    const std::string &getAspectRatio() const {
        return m_aspectRatio;
    }
    void setAspectRatio(const std::string &ar) {
        if (m_aspectRatio != ar) {
            m_aspectRatio = ar;
            markDirty();
        }
    }

    const std::string &getResolution() const {
        return m_resolution;
    }
    void setResolution(const std::string &res) {
        if (m_resolution != res) {
            m_resolution = res;
            markDirty();
        }
    }

    const std::string &getModel() const {
        return m_model;
    }
    void setModel(const std::string &model) {
        if (m_model != model) {
            m_model = model;
            markDirty();
        }
    }

    bool isAutoDownload() const {
        return m_autoDownload;
    }
    void setAutoDownload(bool val) {
        m_autoDownload = val;
        markDirty();
    }

    // Normal / Batch API is one global switch shared by the app header, the Task Queue panel and every
    // generation node. Saved per-node values from older projects are kept in the file but no longer drive it.
    static bool& globalBatchMode() { static bool value = false; return value; }
    bool isBatchApiMode() const {
        return globalBatchMode();
    }
    void setBatchApiMode(bool val) {
        m_batchApiMode = val; // legacy per-node value, retained for file compatibility only
        markDirty();
    }

    bool isGenerating() const {
        return m_isGenerating;
    }
    void setGenerating(bool val) {
        if (m_isGenerating != val) {
            m_isGenerating = val;
            markDirty();
        }
    }

    const std::vector<std::string> &getTags() const {
        return m_tags;
    }
    void setTags(const std::vector<std::string> &tags) {
        m_tags = tags;
    }
    void addTag(const std::string &tag) {
        m_tags.push_back(tag);
    }

    const std::vector<std::string> &getHistoryOutputs() const {
        return m_historyOutputs;
    }
    void addHistoryOutput(const std::string &path) {
        m_historyOutputs.push_back(path);
    }

    const std::unordered_map<std::string, std::string> &getProperties() const {
        return m_properties;
    }
    void setProperty(const std::string &key, const std::string &val) {
        auto it = m_properties.find(key);
        if (it != m_properties.end() && it->second == val)
            return;
        m_properties[key] = val;
        markDirty();
    }
    std::string getProperty(const std::string &key, const std::string &defVal = "") const {
        auto it = m_properties.find(key);
        return it != m_properties.end() ? it->second : defVal;
    }

    int getHoveredHeaderButton() const {
        return m_hoveredHeaderButton;
    }
    void setHoveredHeaderButton(int btn) {
        if (m_hoveredHeaderButton != btn) {
            m_hoveredHeaderButton = btn;
            m_version++;
        }
    }

    bool isImageAreaHovered() const {
        return m_isImageAreaHovered;
    }
    void setImageAreaHovered(bool h) {
        if (m_isImageAreaHovered != h) {
            m_isImageAreaHovered = h;
            m_version++;
        }
    }

    int getHoveredImageActionBtn() const {
        return m_hoveredImageActionBtn;
    }
    void setHoveredImageActionBtn(int btn) {
        if (m_hoveredImageActionBtn != btn) {
            m_hoveredImageActionBtn = btn;
            m_version++;
        }
    }

    // ImageInput Node Helpers & Multi-Asset Support
    int getImageInputMode() const {
        std::string v = getProperty("image_input_mode", "3"); // Default: 3 (MultipleGrid)
        return std::atoi(v.c_str());
    }
    void setImageInputMode(int mode) {
        setProperty("image_input_mode", std::to_string(mode));
        syncVisualOutputType();
        markDirty();
    }

    std::string getImageInputSetting(const std::string &key, const std::string &fallback = "") const;
    void setImageInputSetting(const std::string &key, const std::string &value);
    int getGridRows() const {
        std::string v = getImageInputSetting("grid_rows", "2");
        return std::clamp(std::atoi(v.c_str()), 1, 10);
    }
    void setGridRows(int r) {
        setImageInputSetting("grid_rows", std::to_string(std::clamp(r, 1, 10)));
        markDirty();
    }

    int getGridCols() const {
        std::string v = getImageInputSetting("grid_cols", "2");
        return std::clamp(std::atoi(v.c_str()), 1, 10);
    }
    void setGridCols(int c) {
        setImageInputSetting("grid_cols", std::to_string(std::clamp(c, 1, 10)));
        markDirty();
    }

    float getCropX() const {
        std::string v = getImageInputSetting("crop_x", "0.0");
        return static_cast<float>(std::atof(v.c_str()));
    }
    float getCropY() const {
        std::string v = getImageInputSetting("crop_y", "0.0");
        return static_cast<float>(std::atof(v.c_str()));
    }
    float getCropW() const {
        std::string v = getImageInputSetting("crop_w", "1.0");
        float val = static_cast<float>(std::atof(v.c_str()));
        return val <= 0.0f ? 1.0f : val;
    }
    float getCropH() const {
        std::string v = getImageInputSetting("crop_h", "1.0");
        float val = static_cast<float>(std::atof(v.c_str()));
        return val <= 0.0f ? 1.0f : val;
    }
    void setCropBounds(float x, float y, float w, float h) {
        setImageInputSetting("crop_x", std::to_string(x));
        setImageInputSetting("crop_y", std::to_string(y));
        setImageInputSetting("crop_w", std::to_string(w));
        setImageInputSetting("crop_h", std::to_string(h));
        markDirty();
    }

    bool isBorderThicknessEnabled() const {
        return getImageInputSetting("border_thickness_enabled", "0") == "1";
    }
    void setBorderThicknessEnabled(bool v) {
        setImageInputSetting("border_thickness_enabled", v ? "1" : "0");
        markDirty();
    }

    bool isCustomDividersEnabled() const {
        if(m_kind==NodeKind::ImageInput && (getImageInputMode()==3 || getImageInputMode()==4))return true;
        return getImageInputSetting("custom_dividers_enabled", "0") == "1";
    }
    void setCustomDividersEnabled(bool v) {
        setImageInputSetting("custom_dividers_enabled", v ? "1" : "0");
        markDirty();
    }

    bool isIncludeOriginal() const {
        return getProperty("include_original", "1") == "1";
    }
    void setIncludeOriginal(bool v) {
        setProperty("include_original", v ? "1" : "0");
        markDirty();
    }

    std::string getAssetName() const {
        return getProperty("asset_name", "Asset_Name");
    }
    void setAssetName(const std::string &name) {
        setProperty("asset_name", name.empty() ? "Asset_Name" : name);
        markDirty();
    }

    int getBatchSubMode() const {
        std::string v = getProperty("batch_submode", "1");
        return std::atoi(v.c_str());
    }
    void setBatchSubMode(int sm) {
        setProperty("batch_submode", std::to_string(sm));
        markDirty();
    }

    bool isSlicesDrawerExpanded() const {
        return getProperty("slices_drawer_expanded", "1") == "1";
    }
    void setSlicesDrawerExpanded(bool exp) {
        setProperty("slices_drawer_expanded", exp ? "1" : "0");
        markDirty();
    }

    const std::vector<std::string> &getBatchFiles() const {
        return m_batchFiles;
    }
    void setBatchFiles(const std::vector<std::string> &files) {
        m_batchFiles = files;
        markDirty();
    }
    void addBatchFile(const std::string &file) {
        m_batchFiles.push_back(file);
        markDirty();
    }
    void clearBatchFiles() {
        m_batchFiles.clear();
        markDirty();
    }

    int getSelectedBatchIndex() const {
        return m_selectedBatchIndex;
    }
    void setSelectedBatchIndex(int idx) {
        m_selectedBatchIndex = idx;
        markDirty();
    }

    int getHoveredSliceIndex() const {
        return m_hoveredSliceIndex;
    }
    void setHoveredSliceIndex(int idx) {
        if (m_hoveredSliceIndex != idx) {
            m_hoveredSliceIndex = idx;
            m_version++;
        }
    }

    const std::vector<std::string> &getGeneratedSlicePaths() const {
        return m_generatedSlicePaths;
    }
    void setGeneratedSlicePaths(const std::vector<std::string> &paths) {
        m_generatedSlicePaths = paths;
    }

    std::vector<std::pair<QRectF, QString>> computeGridSliceRects() const;

    bool isIndividualGridSettings() const {
        return getProperty("individual_grid_settings", "0") == "1";
    }
    void setIndividualGridSettings(bool val) {
        setProperty("individual_grid_settings", val ? "1" : "0");
        markDirty();
    }

    void applyCurrentGridToAll();
    void resetGridForAll();
    void resetGridForCurrent();

    struct FrameItem {
        QRectF rect{0.1, 0.1, 0.8, 0.8};
        std::string name;
        int cols{1};
        int rows{1};
        std::vector<float> colDividers;
        std::vector<float> rowDividers;
        std::vector<QPointF> polygon; // normalized image coordinates; non-empty = N-gon crop (rect is its bounding box)
    };

    // Multiple Frames Mode (Mode 2) helpers
    std::vector<QRectF> getFrames() const;
    void setFrames(const std::vector<QRectF> &frames);
    std::vector<FrameItem> getFrameItems() const;
    void setFrameItems(const std::vector<FrameItem> &items);
    void addFrame(const QRectF &r);
    void deleteSelectedFrame();
    void duplicateSelectedFrame();
    void clearAllFrames();
    int getSelectedFrameIndex() const {
        return m_selectedFrameIndex;
    }
    void setSelectedFrameIndex(int idx) {
        m_selectedFrameIndex = idx;
        markDirty();
    }
    void updateSelectedFrameDimensions(float w, float h);
    void applyAspectToSelectedFrame(const std::string &aspect);
    void updateSelectedFrameGrid(int cols, int rows);
    void applyFramesPresetLayout(int rows, int cols);
    void setSelectedFrameName(const std::string &name);
    std::string getSelectedFrameName() const;
    std::vector<std::pair<QRectF, QString>> computeFrameSliceRects() const;
    // Polygon of each rectangle computeFrameSliceRects() returns (empty for plain rectangles).
    std::vector<std::vector<QPointF>> computeFrameSlicePolygons() const;
    // Frame crop tools: "frame" (rectangles) or "polygon" (N-gon, built by clicking points).
    std::string getFrameTool() const { return getProperty("frame_tool", "frame"); }
    void setFrameTool(const std::string &tool) { setProperty("frame_tool", tool); }
    std::vector<QPointF> getPolygonDraft() const;
    void setPolygonDraft(const std::vector<QPointF> &points);
    void addPolygonFrame(const std::vector<QPointF> &points);
    static QRectF polygonBounds(const std::vector<QPointF> &points);

    // Grid Selected Cells (Mode 3) helpers
    std::vector<int> getSelectedGridCells() const;
    void setSelectedGridCells(const std::vector<int> &cells);
    bool isGridCellSelected(int cellIndex) const;
    void toggleGridCellSelected(int cellIndex);
    void clearSelectedGridCells();

    // ImageOutput Node Helpers
    std::string getProvider() const {
        return getProperty("provider", "gemini");
    }
    void setProvider(const std::string &prov) {
        setProperty("provider", prov);
        markDirty();
    }

    std::string getQuality() const {
        return getProperty("quality", "high");
    }
    void setQuality(const std::string &q) {
        setProperty("quality", q);
        markDirty();
    }

    std::string getOutputFormat() const {
        return getProperty("output_format", "png");
    }
    void setOutputFormat(const std::string &fmt) {
        setProperty("output_format", fmt);
        markDirty();
    }

    std::string getCustomPrompt() const {
        return getProperty("custom_prompt", "");
    }
    void setCustomPrompt(const std::string &p) {
        setProperty("custom_prompt", p);
        markDirty();
    }

    int getSelectedHistoryIndex() const {
        std::string v = getProperty("selected_history_idx", "0");
        return std::atoi(v.c_str());
    }
    void setSelectedHistoryIndex(int idx) {
        setProperty("selected_history_idx", std::to_string(idx));
        markDirty();
    }

    // ImageViewer Multi-Asset & Gallery Support
    std::vector<std::string> getGallerySources() const;
    void setGallerySources(const std::vector<std::string> &srcs);
    void addGallerySource(const std::string &src);
    int getGalleryIndex() const {
        std::string v = getProperty("gallery_index", "0");
        return std::atoi(v.c_str());
    }
    void setGalleryIndex(int idx) {
        setProperty("gallery_index", std::to_string(idx));
        markDirty();
    }
    void cycleGallery(int step);

    // AI Image Editor Node Helpers & Multi-Subwindow Mode
    bool isSequenceMode() const {
        return getProperty("is_sequence_mode", "0") == "1";
    }
    void setSequenceMode(bool seq) {
        setProperty("is_sequence_mode", seq ? "1" : "0");
        markDirty();
    }

    bool isSequentialCombinationMode() const {
        return getProperty("seq_combination_mode", "0") == "1";
    }
    void setSequentialCombinationMode(bool val) {
        setProperty("seq_combination_mode", val ? "1" : "0");
        markDirty();
    }

    bool isSequentialPromptMode() const {
        return getProperty("seq_prompt_mode", "0") == "1";
    }
    void setSequentialPromptMode(bool val) {
        setProperty("seq_prompt_mode", val ? "1" : "0");
        markDirty();
    }

    bool isSequentialEditingWithPrompts() const {
        return getProperty("seq_editing_prompts", "0") == "1";
    }
    void setSequentialEditingWithPrompts(bool val) {
        setProperty("seq_editing_prompts", val ? "1" : "0");
        markDirty();
    }

    int getSequenceFrameCount() const {
        std::string v = getProperty("seq_frame_count", "12");
        return std::clamp(std::atoi(v.c_str()), 1, 64);
    }
    void setSequenceFrameCount(int cnt) {
        setProperty("seq_frame_count", std::to_string(std::clamp(cnt, 1, 64)));
        markDirty();
    }

    bool isAutoInsertIntoNode() const {
        return getProperty("auto_insert_node", "1") == "1";
    }
    void setAutoInsertIntoNode(bool val) {
        setProperty("auto_insert_node", val ? "1" : "0");
        markDirty();
    }

    int getSelectedSourceFrameIndex() const {
        std::string v = getProperty("selected_source_frame", "0");
        return std::atoi(v.c_str());
    }
    void setSelectedSourceFrameIndex(int idx) {
        setProperty("selected_source_frame", std::to_string(idx));
        markDirty();
    }

    const std::vector<std::string> &getEditorInputImages() const {
        return m_editorInputImages;
    }
    void setEditorInputImages(const std::vector<std::string> &imgs) {
        m_editorInputImages = imgs;
        markDirty();
    }
    void addEditorInputImage(const std::string &img) {
        m_editorInputImages.push_back(img);
        markDirty();
    }
    void clearEditorInputImages() {
        m_editorInputImages.clear();
        markDirty();
    }

    const std::vector<std::string> &getEditorOutputImages() const {
        return m_editorOutputImages;
    }
    const std::vector<std::string> &getEditorInputImagesB() const {
        return m_editorInputImagesB;
    }
    void setEditorInputImagesB(const std::vector<std::string> &imgs) {
        m_editorInputImagesB = imgs;
        markDirty();
    }
    // Generation history of this node: every output ever produced here, oldest first, kept until the node closes.
    std::vector<std::string> propertyLines(const char *key) const {
        std::vector<std::string> result;
        const std::string all = getProperty(key, "");
        size_t start = 0;
        while (start <= all.size()) {
            size_t end = all.find('\n', start);
            if (end == std::string::npos) end = all.size();
            if (end > start) result.push_back(all.substr(start, end - start));
            start = end + 1;
        }
        return result;
    }
    void storePropertyLines(const char *key, const std::vector<std::string> &lines) {
        std::string joined;
        for (const auto &item : lines) joined += item + "\n";
        setProperty(key, joined);
    }
    std::vector<std::string> getEditorHistory() const { return propertyLines("editor_history"); }
    void recordEditorHistory(const std::vector<std::string> &imgs) {
        auto history = getEditorHistory();
        const auto removed = propertyLines("editor_history_removed");
        bool changed = false;
        for (const auto &img : imgs) {
            if (img.empty() || std::find(history.begin(), history.end(), img) != history.end() ||
                std::find(removed.begin(), removed.end(), img) != removed.end()) continue;
            history.push_back(img);
            changed = true;
        }
        if (changed) storePropertyLines("editor_history", history);
    }
    void removeEditorHistory(const std::vector<std::string> &paths) {
        auto history = getEditorHistory();
        auto removed = propertyLines("editor_history_removed");
        auto selected = propertyLines("editor_history_sel");
        for (const auto &path : paths) {
            history.erase(std::remove(history.begin(), history.end(), path), history.end());
            selected.erase(std::remove(selected.begin(), selected.end(), path), selected.end());
            if (std::find(removed.begin(), removed.end(), path) == removed.end()) removed.push_back(path);
        }
        storePropertyLines("editor_history", history);
        storePropertyLines("editor_history_sel", selected);
        storePropertyLines("editor_history_removed", removed);
        markDirty();
    }
    bool isEditorHistoryChecked(const std::string &path) const {
        const auto selected = propertyLines("editor_history_sel");
        return std::find(selected.begin(), selected.end(), path) != selected.end();
    }
    void setEditorHistorySelection(const std::vector<std::string> &paths) {
        storePropertyLines("editor_history_sel", paths);
        markDirty();
    }
    std::vector<std::string> getEditorHistorySelected() const {
        const auto selected = propertyLines("editor_history_sel");
        std::vector<std::string> result;
        for (const auto &path : getEditorHistory())
            if (std::find(selected.begin(), selected.end(), path) != selected.end()) result.push_back(path);
        return result;
    }
    void setEditorOutputImages(const std::vector<std::string> &imgs) {
        m_editorOutputImages = imgs;
        recordEditorHistory(imgs);
        markDirty();
    }
    void addEditorOutputImage(const std::string &img) {
        m_editorOutputImages.push_back(img);
        recordEditorHistory({img});
        markDirty();
    }
    void clearEditorOutputImages() {
        m_editorOutputImages.clear();
        markDirty();
    }

    bool isEditorInputChecked(int idx) const {
        std::string v = getProperty("editor_in_chk_" + std::to_string(idx), "1");
        return v == "1";
    }
    void setEditorInputChecked(int idx, bool chk) {
        setProperty("editor_in_chk_" + std::to_string(idx), chk ? "1" : "0");
        markDirty();
    }

    // Input B has its own selection (which B images are sent as shared references).
    bool isEditorInputChecked(int idx, bool bankB) const {
        return !bankB ? isEditorInputChecked(idx) : getProperty("editor_in_chk_b_" + std::to_string(idx), "1") == "1";
    }
    void setEditorInputChecked(int idx, bool chk, bool bankB) {
        if (!bankB) { setEditorInputChecked(idx, chk); return; }
        setProperty("editor_in_chk_b_" + std::to_string(idx), chk ? "1" : "0");
        markDirty();
    }
    bool isEditorOutputChecked(int idx) const {
        std::string v = getProperty("editor_out_chk_" + std::to_string(idx), "1");
        return v == "1";
    }
    void setEditorOutputChecked(int idx, bool chk) {
        setProperty("editor_out_chk_" + std::to_string(idx), chk ? "1" : "0");
        markDirty();
    }

    int getEditorRangeStart() const {
        return std::clamp(std::atoi(getProperty("editor_range_start", "1").c_str()), 1, 64);
    }
    void setEditorRangeStart(int v) {
        setProperty("editor_range_start", std::to_string(std::clamp(v, 1, 64)));
        markDirty();
    }

    int getEditorRangeEnd() const {
        return std::clamp(std::atoi(getProperty("editor_range_end", "12").c_str()), 1, 64);
    }
    void setEditorRangeEnd(int v) {
        setProperty("editor_range_end", std::to_string(std::clamp(v, 1, 64)));
        markDirty();
    }

    int getEditorSelectedOutputIndex() const {
        return std::atoi(getProperty("editor_sel_out_idx", "0").c_str());
    }
    void setEditorSelectedOutputIndex(int idx) {
        setProperty("editor_sel_out_idx", std::to_string(idx));
        markDirty();
    }

    void markDirty() {
        m_version++;
    }
    uint32_t getVersion() const {
        return m_version;
    }

    // Refresh layout of input/output sockets along the sides of the node
    void updatePortLayout();

    static std::string getNodeKindName(NodeKind kind);
    static DirectX::XMFLOAT4 getDefaultHeaderColor(NodeKind kind);

  protected:
    NodeKind m_kind{NodeKind::Custom};
    std::string m_subtitle;
    DirectX::XMFLOAT4 m_headerColor{0.15f, 0.45f, 0.85f, 1.0f};
    float m_headerHeight{36.0f};
    bool m_headerHidden{false};
    bool m_isCollapsed{false};
    bool m_isPinned{false};
    DockSlot m_dockSlot{DockSlot::None};
    bool m_inWindow{false};
    Rect m_restoreBounds{};
    bool m_isResizeGripHovered{false};
    int m_hoveredEditorControl{-1};
    bool m_isTextEditing{false};
    int m_hoveredHeaderButton{-1};
    bool m_isImageAreaHovered{false};
    int m_hoveredImageActionBtn{-1};
    float m_expandedHeight{200.0f};

    std::vector<NodePort> m_inputPorts;
    std::vector<NodePort> m_outputPorts;

    std::string m_contentText;
    std::string m_imagePathA;
    std::string m_imagePathB;
    std::string m_outputImagePath;
    std::string m_aspectRatio{"1:1"};
    std::string m_resolution{"1024x1024"};
    std::string m_model{"gemini-2.5-flash-image"};
    bool m_autoDownload{false};
    bool m_batchApiMode{false};
    bool m_isGenerating{false};
    std::vector<std::string> m_tags;
    std::vector<std::string> m_historyOutputs;
    std::vector<std::string> m_batchFiles;
    int m_selectedBatchIndex{0};
    int m_selectedFrameIndex{0};
    int m_hoveredSliceIndex{-1};
    std::vector<std::string> m_generatedSlicePaths;
    std::vector<std::string> m_editorInputImages;
    std::vector<std::string> m_editorOutputImages;
    std::vector<std::string> m_editorInputImagesB;

    std::unordered_map<std::string, std::string> m_properties;
    uint32_t m_version{0};
};

} // namespace Canvas

