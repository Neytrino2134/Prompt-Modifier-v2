#pragma once

#include "CanvasEntity.h"
#include <string>

namespace Canvas {

enum class TextureLoadState {
    Unloaded,
    ThumbnailLoading,
    ThumbnailReady,
    FullResLoading,
    FullResReady,
    Failed
};

class ImageEntity : public CanvasEntity {
public:
    ImageEntity(EntityId id, const std::string& filePath, const Rect& bounds, int originalWidth = 0, int originalHeight = 0);

    const std::string& getFilePath() const { return m_filePath; }
    void setFilePath(const std::string& path) { m_filePath = path; }

    int getOriginalWidth() const { return m_originalWidth; }
    int getOriginalHeight() const { return m_originalHeight; }
    void setOriginalDimensions(int w, int h);

    float getAspectRatio() const { return m_aspectRatio; }

    TextureLoadState getTextureState() const { return m_textureState; }
    void setTextureState(TextureLoadState state) { m_textureState = state; }

    const std::string& getTextureKey() const { return m_textureKey; }
    void setTextureKey(const std::string& key) { m_textureKey = key; }

    // Memory / synthetic image payload for clipboard/benchmarks
    const std::vector<uint8_t>& getRawPixelData() const { return m_rawPixelData; }
    void setRawPixelData(std::vector<uint8_t> data, int w, int h);
    bool hasInlinePixelData() const { return !m_rawPixelData.empty(); }
    void clearInlinePixelData() { m_rawPixelData.clear(); m_rawPixelData.shrink_to_fit(); }

    // A nodeless text frame: just a bordered rectangle with text, drawn from this string.
    bool isTextFrame() const { return m_textFrame; }
    void setTextFrame(bool on) { m_textFrame = on; }
    const std::string& getText() const { return m_text; }
    void setText(const std::string& text) { m_text = text; ++m_textRevision; }
    unsigned getTextRevision() const { return m_textRevision; }

    // Same font controls as a Note node: size, bold, italic, alignment (0 left, 1 centre, 2 right) and colour.
    struct TextStyle {
        int fontSize{16};
        bool bold{false}, italic{false};
        int align{0};
        std::string color{"#e2e8f0"};
    };
    const TextStyle& textStyle() const { return m_textStyle; }
    void setTextStyle(const TextStyle& style) { m_textStyle = style; ++m_textRevision; }

    // In-place editing: the frame itself shows the caret and selection (positions in the text, -1 = not editing).
    bool isTextEditing() const { return m_editCaret >= 0; }
    int editCaret() const { return m_editCaret; }
    int editAnchor() const { return m_editAnchor; }
    void setEditCursor(int caret, int anchor) {
        if (caret == m_editCaret && anchor == m_editAnchor) return;
        m_editCaret = caret; m_editAnchor = anchor; ++m_textRevision;
    }

private:
    TextStyle m_textStyle;
    bool m_textFrame{false};
    std::string m_text;
    unsigned m_textRevision{0};
    std::string m_filePath;
    std::string m_textureKey;
    int m_originalWidth{0};
    int m_originalHeight{0};
    float m_aspectRatio{1.0f};
    TextureLoadState m_textureState{TextureLoadState::Unloaded};

    // Stored for clipboard or synthetic benchmark images
    std::vector<uint8_t> m_rawPixelData;
    int m_editCaret{-1};
    int m_editAnchor{-1};
};

} // namespace Canvas
