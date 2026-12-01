#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "modelviewer/GlbPreviewSession.h"
#include <QPainterPath>
#include <QFile>
#include <QFileInfo>

namespace Rendering::Nodes {

void paintThreeDViewer(const NodePaintContext &context) {
    auto &p = context.painter;
    const auto &node = context.node;
    const float nh = context.height;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;

    std::string modelUrl = node.getProperty("threed_model_url", "");
    std::string fileName = node.getProperty("threed_file_name", "");
    if (fileName.empty() && !modelUrl.empty()) {
        fileName = QFileInfo(QString::fromStdString(modelUrl)).fileName().toStdString();
    }
    std::string bgHex = node.getProperty("threed_bg", "#1e293b");
    bool wireframe = node.getProperty("threed_wireframe", "false") == "true";
    bool autoRotate = node.getProperty("threed_auto_rotate", "true") == "true";
    float yaw = static_cast<float>(std::atof(node.getProperty("threed_yaw", "30").c_str()));
    float pitch = static_cast<float>(std::atof(node.getProperty("threed_pitch", "20").c_str()));
    float distance = static_cast<float>(std::atof(node.getProperty("threed_distance", "2.5").c_str()));
    float exposure = static_cast<float>(std::atof(node.getProperty("threed_exposure", "1.0").c_str()));

    // 1. Top Toolbar: Open GLB / Samples / Auto-Rotate / Reset / Snap
    float barH = 26.0f;
    float curX = 10.0f;

    // Open GLB button
    QRectF openBtn(curX, contentY, 80, barH);
    p.setPen(Qt::NoPen);
    p.setBrush(UI::Theme::color(2, 132, 199));
    p.drawRoundedRect(openBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
    p.setPen(Qt::white);
    p.drawText(openBtn, Qt::AlignCenter, UI::I18n::text("📂 Open GLB"));
    curX += 84.0f;

    // Samples button
    QRectF samplesBtn(curX, contentY, 74, barH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(samplesBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(7.5f, QFont::Normal));
    p.setPen(UI::Theme::color(226, 232, 240));
    p.drawText(samplesBtn, Qt::AlignCenter, UI::I18n::text("📦 Samples ▾"));
    curX += 78.0f;

    // Auto-Rotate Toggle Pill
    QRectF autoBtn(curX, contentY, 32, barH);
    p.setPen(autoRotate ? Qt::NoPen : QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(autoRotate ? UI::Theme::color(14, 165, 233) : UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(autoBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f));
    p.setPen(Qt::white);
    p.drawText(autoBtn, Qt::AlignCenter, UI::I18n::text("🔄"));
    curX += 36.0f;

    // Reset Camera Button
    QRectF resetBtn(curX, contentY, 32, barH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(resetBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f));
    p.setPen(UI::Theme::color(226, 232, 240));
    p.drawText(resetBtn, Qt::AlignCenter, UI::I18n::text("👁"));
    curX += 36.0f;

    // Snapshot Button
    QRectF snapBtn(curX, contentY, 32, barH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(snapBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f));
    p.setPen(UI::Theme::color(56, 189, 248));
    p.drawText(snapBtn, Qt::AlignCenter, UI::I18n::text("📸"));

    // Right-side filename badge
    if (!fileName.empty()) {
        float nameW = std::min(110.0f, (10 + contentW) - (curX + 38.0f));
        if (nameW > 30.0f) {
            QRectF nameBox(10 + contentW - nameW, contentY, nameW, barH);
            p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
            p.setBrush(UI::Theme::color(15, 23, 42));
            p.drawRoundedRect(nameBox, 3.0, 3.0);
            p.setFont(makeNodeFont(6.5f));
            p.setPen(UI::Theme::color(56, 189, 248));
            p.drawText(nameBox.adjusted(4, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, UI::I18n::text(QString::fromStdString(fileName)));
        }
    }

    // 2. Main 3D Viewport Box
    float vpY = contentY + barH + 6.0f;
    float bottomRowH = 32.0f;
    float vpH = nh - vpY - bottomRowH - 12.0f;
    QRectF vpRect(10, vpY, contentW, vpH);

    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(QColor(QString::fromStdString(bgHex)));
    p.drawRoundedRect(vpRect, 6.0, 6.0);

    // The viewer keeps the last frame while the next camera state renders.
    Services::GlbRenderOptions opt;
    opt.width = static_cast<int>(contentW);
    opt.height = static_cast<int>(vpH);
    opt.yaw = yaw;
    opt.pitch = pitch;
    opt.distance = distance;
    opt.backgroundColor = QColor(QString::fromStdString(bgHex));
    opt.wireframe = wireframe;
    opt.exposure = exposure;
    opt.meshColor = UI::Theme::color(0, 210, 255);

    auto& previews = ModelViewer::CanvasPreviews::instance();
    auto& viewport = previews.session(node.getId());
    viewport.setSource(QString::fromStdString(modelUrl));
    opt.yaw += previews.turntableYaw(node.getId(), autoRotate && !viewport.frame().isNull());
    if (vpH > 0 && contentW > 0) viewport.request(opt);
    if (!viewport.frame().isNull()) {
        const auto& renderImg = viewport.frame();
        if (!renderImg.isNull()) {
            p.save();
            QPainterPath clip;
            clip.addRoundedRect(vpRect.adjusted(1, 1, -1, -1), 5.0, 5.0);
            p.setClipPath(clip);
            const QSizeF fitted = QSizeF(renderImg.size()).scaled(vpRect.size(), Qt::KeepAspectRatio);
            p.drawImage(QRectF(vpRect.center()-QPointF(fitted.width()/2,fitted.height()/2),fitted),renderImg);

            // Overlay camera interaction hint
            p.setFont(makeNodeFont(6.5f));
            p.setPen(UI::Theme::color(148, 163, 184, 160));
            p.drawText(vpRect.adjusted(0, 0, 0, -6), Qt::AlignBottom | Qt::AlignHCenter, UI::I18n::text("Drag to Orbit • Wheel to Zoom"));
            p.restore();
        }
    } else {
        p.setFont(makeNodeFont(8.0f));
        p.setPen(UI::Theme::color(100, 116, 139));
        p.drawText(vpRect, Qt::AlignCenter, !viewport.error().isEmpty() ? viewport.error() : modelUrl.empty()
            ? UI::I18n::text("Drop a GLB file or connect a 3D Generator") : UI::I18n::text("Loading GLB…"));
    }

    // 3. Bottom Bar: Color Swatches & Wireframe Toggle & Inspector
    float btmY = vpRect.bottom() + 6.0f;
    float swatchX = 14.0f;
    const char *colors[] = {"#1e293b", "#0f172a", "#000000", "#374151", "#f8fafc"};
    for (const char *c : colors) {
        QRectF sw(swatchX, btmY + 4.0f, 18.0f, 18.0f);
        bool isCur = (bgHex == c);
        p.setPen(isCur ? QPen(UI::Theme::color(0, 210, 255), 1.8) : QPen(UI::Theme::color(71, 85, 105), 1.0));
        p.setBrush(QColor(c));
        p.drawEllipse(sw);
        swatchX += 24.0f;
    }

    // Wireframe toggle
    QRectF wireR(swatchX + 6.0f, btmY + 2.0f, 76.0f, 22.0f);
    p.setPen(wireframe ? Qt::NoPen : QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(wireframe ? UI::Theme::color(2, 132, 199) : UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(wireR, 3.0, 3.0);
    p.setFont(makeNodeFont(7.0f, wireframe ? QFont::Bold : QFont::Normal));
    p.setPen(wireframe ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(wireR, Qt::AlignCenter, UI::I18n::text(wireframe ? "✓ Wireframe" : "🕸 Wireframe"));

    // Modal Inspector button
    float modalW = 86.0f;
    QRectF modalBtn(10 + contentW - modalW, btmY + 2.0f, modalW, 22.0f);
    p.setPen(QPen(UI::Theme::color(56, 189, 248), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(modalBtn, 3.0, 3.0);
    p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(56, 189, 248));
    p.drawText(modalBtn, Qt::AlignCenter, UI::I18n::text("🖥️ Inspector"));
}

} // namespace Rendering::Nodes
