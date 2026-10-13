#include "ImageInputPaintSupport.h"
namespace Rendering::Nodes {
void paintImageInputOptions(const ImageInputPaintContext &state) {
    auto &p = state.p;
    const auto &node = state.node;
    const auto &layout = state.layout;
    // ==========================================
    // 4. OPTIONS SECTION (2 LARGE SLIDING TOGGLES)
    // ==========================================
    auto drawToggleCard = [&](QRectF rect, const QString &title, const QString &subtitle, int toggleId,
                              bool isOn) {
        state.panel(rect);
        if (node.getHoveredEditorControl() == toggleId) {
            p.setBrush(QColor(26, 49, 66));
            p.drawRoundedRect(rect, 8.0, 8.0);
        }

        const float trackW = 44.0f * layout.scale;
        const float trackH = 24.0f * layout.scale;

        // Title
        p.setFont(makeNodeFont(8.2f * layout.scale, QFont::DemiBold));
        p.setPen(QColor(217, 231, 249));
        p.drawText(QRectF(rect.x() + 12, rect.y() + 4, rect.width() - trackW - 24, 22.0f * layout.scale),
                   Qt::AlignLeft | Qt::AlignVCenter, title);

        // Subtitle
        p.setFont(makeNodeFont(6.8f * layout.scale, QFont::Normal));
        p.setPen(QColor(130, 153, 180));
        p.drawText(
            QRectF(rect.x() + 12, rect.y() + 26.0f * layout.scale, rect.width() - 20, 20.0f * layout.scale),
            Qt::AlignLeft | Qt::AlignVCenter, subtitle);

        // Animated Sliding Toggle Switch
        const float prog = ToggleAnimationManager::instance().progress(node.getId(), toggleId, isOn);
        QRectF track(rect.right() - trackW - 12, rect.y() + 6.0f * layout.scale, trackW, trackH);
        p.setPen(Qt::NoPen);
        const int r = static_cast<int>(53 + (0 - 53) * prog);
        const int g = static_cast<int>(69 + (165 - 69) * prog);
        const int b = static_cast<int>(91 + (202 - 91) * prog);
        p.setBrush(QColor(r, g, b));
        p.drawRoundedRect(track, trackH * 0.5f, trackH * 0.5f);
        p.setBrush(QColor(231, 241, 253));
        const float thumbX = track.x() + (3.0f + prog * 20.0f) * layout.scale;
        p.drawEllipse(
            QRectF(thumbX, track.y() + 3.0f * layout.scale, 18.0f * layout.scale, 18.0f * layout.scale));
    };

    drawToggleCard(layout.toggleIncludeOriginal(), "Include original image", "Keep source image with assets",
                   Canvas::ImageInputLayout::ToggleIncludeOrig, node.isIncludeOriginal());

    drawToggleCard(layout.toggleBorderThickness(), "Border thickness", "Add spacing between tiles",
                   Canvas::ImageInputLayout::ToggleBorderThick, node.isBorderThicknessEnabled());

    // ==========================================
    // 5. ASSET SET ROW (NAME FIELD & PACK INFO)
    // ==========================================
    QRectF asPanel = layout.assetSetPanel();
    state.panel(asPanel, QColor(15, 23, 42));

    // Cube icon + Title
    p.setFont(makeNodeFont(8.0f * layout.scale, QFont::Bold));
    p.setPen(QColor(222, 238, 255));
    p.drawText(QRectF(asPanel.left() + 10, asPanel.top(), 120, asPanel.height()),
               Qt::AlignVCenter | Qt::AlignLeft, "🧊  Asset Set");

    p.setFont(makeNodeFont(7.0f * layout.scale, QFont::Normal));
    p.setPen(QColor(148, 163, 184));
    p.drawText(QRectF(asPanel.left() + 100, asPanel.top(), 150, asPanel.height()),
               Qt::AlignVCenter | Qt::AlignLeft, "Save imported images as asset pack");

    // Asset Name Input Box on right
    QRectF nameBox = layout.assetNameInputBox();
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(9, 14, 24));
    p.drawRoundedRect(nameBox, 4.0, 4.0);

    p.setFont(makeNodeFont(7.2f * layout.scale, QFont::DemiBold));
    p.setPen(QColor(241, 245, 249));
    QString nameText = QString::fromStdString(node.getAssetName());
    p.drawText(nameBox.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft,
               nameText.isEmpty() ? "Asset_Name" : nameText);

    // ==========================================
    // 6. BOTTOM ACTION BUTTONS (LARGE WIDE CARDS)
    // ==========================================
    QRectF btnZip = layout.btnDownloadZip();
    bool zipHover = (node.getHoveredEditorControl() == Canvas::ImageInputLayout::DownloadZip);
    p.setPen(Qt::NoPen);
    p.setBrush(zipHover ? QColor(3, 105, 161) : QColor(2, 132, 199));
    p.drawRoundedRect(btnZip, 7.0, 7.0);
    p.setFont(makeNodeFont(8.5f * layout.scale, QFont::Bold));
    p.setPen(QColor(255, 255, 255));
    p.drawText(btnZip, Qt::AlignCenter, "⬇  Download All (ZIP)");

    QRectF btnNote = layout.btnSendToNote();
    bool noteHover = (node.getHoveredEditorControl() == Canvas::ImageInputLayout::SendToNote);
    p.setPen(Qt::NoPen);
    p.setBrush(noteHover ? QColor(13, 148, 136) : QColor(16, 185, 129));
    p.drawRoundedRect(btnNote, 7.0, 7.0);
    p.setFont(makeNodeFont(8.5f * layout.scale, QFont::Bold));
    p.setPen(QColor(255, 255, 255));
    p.drawText(btnNote, Qt::AlignCenter, "📝  Send to Note");
}
} // namespace Rendering::Nodes
