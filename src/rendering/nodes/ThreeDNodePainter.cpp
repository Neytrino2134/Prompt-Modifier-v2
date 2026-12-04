#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "services/PreviewImageCache.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "services/GlbModelLoader.h"
#include "services/TripoModels.h"
#include <QPainterPath>
#include <QFile>
#include <QFileInfo>

namespace Rendering::Nodes {

void paintThreeDGenerator(const NodePaintContext &context) {
    auto &p = context.painter;
    const auto &node = context.node;
    const auto *textController = context.textController;
    const float nh = context.height;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;

    std::string mode = node.getProperty("threed_mode", "multiview_to_3d");
    const QString version = Services::Tripo::normalizeModel(QString::fromStdString(node.getProperty("threed_model_version", Services::Tripo::kDefaultModel)));
    std::string activeTab = node.getProperty("threed_tab", "preview3d");
    std::string status = node.getProperty("threed_status", "idle");
    int progress = std::atoi(node.getProperty("threed_progress", "0").c_str());
    std::string modelUrl = node.getProperty("threed_model_url", "");

    // 1. Top Controls Bar: Mode Pills & Model Version Pill
    float topBarH = 26.0f;
    float modeW = 90.0f;

    // Multiview Pill
    QRectF multiRect(10, contentY, modeW, topBarH);
    bool isMulti = (mode == "multiview_to_3d");
    p.setPen(isMulti ? Qt::NoPen : QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(isMulti ? UI::Theme::color(2, 132, 199) : UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(multiRect, 4.0, 4.0);
    p.setFont(makeNodeFont(7.5f, isMulti ? QFont::Bold : QFont::Normal));
    p.setPen(isMulti ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(multiRect, Qt::AlignCenter, UI::I18n::text("⬚ Multiview"));

    // Single Pill
    QRectF singleRect(multiRect.right() + 4.0f, contentY, 74.0f, topBarH);
    bool isSingle = !isMulti;
    p.setPen(isSingle ? Qt::NoPen : QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(isSingle ? UI::Theme::color(2, 132, 199) : UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(singleRect, 4.0, 4.0);
    p.setFont(makeNodeFont(7.5f, isSingle ? QFont::Bold : QFont::Normal));
    p.setPen(isSingle ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(singleRect, Qt::AlignCenter, UI::I18n::text("🖼️ Single"));

    // Version Pill
    float verW = 60.0f;
    QRectF verRect(10 + contentW - verW, contentY, verW, topBarH);
    p.setPen(QPen(UI::Theme::color(71, 85, 105), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.drawRoundedRect(verRect, 4.0, 4.0);
    p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
    p.setPen(UI::Theme::color(56, 189, 248));
    p.drawText(verRect, Qt::AlignCenter, Services::Tripo::modelLabel(version));

    // 2. Navigation Tabs (3D Preview / Rendered / Settings)
    float tabY = contentY + topBarH + 6.0f;
    float tabH = 24.0f;
    float tabW = (contentW - 8.0f) / 3.0f;

    struct TabItem {
        std::string id;
        QString label;
    };
    TabItem tabs[3] = {
        {"preview3d", "📦 3D Preview"}, {"rendered", "🎬 Rendered"}, {"settings", "⚙️ Settings"}};

    for (int t = 0; t < 3; ++t) {
        QRectF tr(10 + t * (tabW + 4.0f), tabY, tabW, tabH);
        bool isActive = (activeTab == tabs[t].id);
        p.setPen(isActive ? Qt::NoPen : QPen(UI::Theme::color(43, 58, 80), 1.0));
        p.setBrush(isActive ? UI::Theme::color(14, 165, 233) : UI::Theme::color(19, 27, 41));
        p.drawRoundedRect(tr, 4.0, 4.0);
        p.setFont(makeNodeFont(7.5f, isActive ? QFont::Bold : QFont::Normal));
        p.setPen(isActive ? Qt::white : UI::Theme::color(148, 163, 184));
        p.drawText(tr, Qt::AlignCenter, UI::I18n::text(tabs[t].label));
    }

    // 3. Tab Body
    float bodyY = tabY + tabH + 6.0f;
    float bottomH = 76.0f; // Status & buttons area
    float tabBodyH = nh - bodyY - bottomH - 8.0f;

    if (activeTab == "preview3d") {
        // View Slots
        float slotsH = 150.0f;
        QRectF slotsArea(10, bodyY, contentW, slotsH);

        if (isMulti) {
            float slotW = (contentW - 6.0f) * 0.5f;
            float slotH = (slotsH - 6.0f) * 0.5f;

            struct SlotInfo {
                std::string key;
                QString title;
                int row;
                int col;
                bool required;
            };
            SlotInfo slotInfos[4] = {{"front", "FRONT (Req)", 0, 0, true},
                                     {"left", "LEFT", 0, 1, false},
                                     {"back", "BACK", 1, 0, false},
                                     {"right", "RIGHT", 1, 1, false}};

            for (const auto &s : slotInfos) {
                float sx = 10 + s.col * (slotW + 6.0f);
                float sy = bodyY + s.row * (slotH + 6.0f);
                QRectF sr(sx, sy, slotW, slotH);

                p.setPen(QPen(s.required ? UI::Theme::color(2, 132, 199, 120) : UI::Theme::color(51, 65, 85), 1.0,
                              s.required ? Qt::SolidLine : Qt::DashLine));
                p.setBrush(UI::Theme::color(15, 23, 42));
                p.drawRoundedRect(sr, 4.0, 4.0);

                // Slot badge
                QRectF badgeR(sx + 4.0f, sy + 3.0f, slotW - 8.0f, 14.0f);
                p.setFont(makeNodeFont(6.5f, QFont::Bold));
                p.setPen(s.required ? UI::Theme::color(56, 189, 248) : UI::Theme::color(148, 163, 184));
                p.drawText(badgeR, Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text(s.title));

                std::string path = node.getProperty("threed_" + s.key + "_path", "");
                if (path.empty() && s.key == "front") {
                    path = node.getImagePathA();
                }

                if (!path.empty() && QFile::exists(QString::fromStdString(path))) {
                    QImage thumb =
                        Services::PreviewImageCache::instance().getOriginal(QString::fromStdString(path));
                    if (!thumb.isNull()) {
                        QRectF thumbR(sx + 4.0f, sy + 18.0f, slotW - 8.0f, slotH - 22.0f);
                        p.save();
                        QPainterPath clip;
                        clip.addRoundedRect(thumbR, 3.0, 3.0);
                        p.setClipPath(clip);
                        QImage scaled = thumb.scaled(thumbR.size().toSize(), Qt::KeepAspectRatio,
                                                     Qt::SmoothTransformation);
                        QRectF tr(thumbR.x() + (thumbR.width() - scaled.width()) * 0.5f,
                                  thumbR.y() + (thumbR.height() - scaled.height()) * 0.5f, scaled.width(),
                                  scaled.height());
                        p.drawImage(tr, scaled);
                        p.restore();

                        // Clear button [x]
                        QRectF clrR(sx + slotW - 16.0f, sy + 3.0f, 13.0f, 13.0f);
                        p.setPen(Qt::NoPen);
                        p.setBrush(UI::Theme::color(239, 68, 68, 160));
                        p.drawRoundedRect(clrR, 2.0, 2.0);
                        p.setPen(Qt::white);
                        p.setFont(makeNodeFont(6.0f, QFont::Bold));
                        p.drawText(clrR, Qt::AlignCenter, UI::I18n::text("×"));
                    }
                } else {
                    p.setFont(makeNodeFont(7.0f));
                    p.setPen(UI::Theme::color(100, 116, 139));
                    p.drawText(QRectF(sx, sy + 16.0f, slotW, slotH - 16.0f), Qt::AlignCenter, UI::I18n::text("+ Click / Drop"));
                }
            }
        } else {
            // Single Image Slot
            p.setPen(QPen(UI::Theme::color(2, 132, 199, 120), 1.0));
            p.setBrush(UI::Theme::color(15, 23, 42));
            p.drawRoundedRect(slotsArea, 5.0, 5.0);

            std::string path = node.getProperty("threed_front_path", node.getImagePathA());
            if (!path.empty() && QFile::exists(QString::fromStdString(path))) {
                QImage thumb =
                    Services::PreviewImageCache::instance().getOriginal(QString::fromStdString(path));
                if (!thumb.isNull()) {
                    QRectF thumbR = slotsArea.adjusted(6, 6, -6, -6);
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(thumbR, 4.0, 4.0);
                    p.setClipPath(clip);
                    QImage scaled =
                        thumb.scaled(thumbR.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF tr(thumbR.x() + (thumbR.width() - scaled.width()) * 0.5f,
                              thumbR.y() + (thumbR.height() - scaled.height()) * 0.5f, scaled.width(),
                              scaled.height());
                    p.drawImage(tr, scaled);
                    p.restore();
                }
            } else {
                p.setFont(makeNodeFont(8.0f));
                p.setPen(UI::Theme::color(100, 116, 139));
                p.drawText(slotsArea, Qt::AlignCenter, UI::I18n::text("📷 Primary Input Image\nDrop image file or connect upstream Image port"));
            }
        }

        // Prompt Box Area (renderNodeTextField)
        renderNodeTextField(p, node, "threed_prompt", textController);
    } else if (activeTab == "rendered") {
        // Turntable rendered image preview
        QRectF renderArea(10, bodyY, contentW, tabBodyH);
        p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(UI::Theme::color(15, 23, 42));
        p.drawRoundedRect(renderArea, 5.0, 5.0);

        std::string outImg = node.getOutputImagePath();
        if (!outImg.empty() && QFile::exists(QString::fromStdString(outImg))) {
            QImage img = Services::PreviewImageCache::instance().getOriginal(QString::fromStdString(outImg));
            if (!img.isNull()) {
                p.save();
                QPainterPath clip;
                clip.addRoundedRect(renderArea.adjusted(2, 2, -2, -2), 4.0, 4.0);
                p.setClipPath(clip);
                QImage scaled =
                    img.scaled(renderArea.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                QRectF tr(renderArea.x() + (renderArea.width() - scaled.width()) * 0.5f,
                          renderArea.y() + (renderArea.height() - scaled.height()) * 0.5f, scaled.width(),
                          scaled.height());
                p.drawImage(tr, scaled);
                p.restore();
            }
        } else {
            p.setFont(makeNodeFont(8.0f));
            p.setPen(UI::Theme::color(100, 116, 139));
            p.drawText(renderArea, Qt::AlignCenter, UI::I18n::text("🎬 Turntable Render\nGenerates along with 3D mesh"));
        }
    } else if (activeTab == "settings") {
        // Settings parameters panel
        QRectF setArea(10, bodyY, contentW, tabBodyH);
        p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(UI::Theme::color(15, 23, 42));
        p.drawRoundedRect(setArea, 5.0, 5.0);

        float rowY = bodyY + 8.0f;
        float rowH = 22.0f;
        float marginX = 18.0f;

        // Row 1: Texture & PBR
        bool texture = node.getProperty("threed_texture", "true") == "true";
        bool pbr = node.getProperty("threed_pbr", "true") == "true";

        QRectF texPill(marginX, rowY, 110, rowH);
        p.setPen(texture ? Qt::NoPen : QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(texture ? UI::Theme::color(16, 185, 129, 180) : UI::Theme::color(30, 41, 59));
        p.drawRoundedRect(texPill, 4.0, 4.0);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(texture ? Qt::white : UI::Theme::color(148, 163, 184));
        p.drawText(texPill, Qt::AlignCenter, UI::I18n::text(texture ? "✓ Texture: ON" : "○ Texture: OFF"));

        QRectF pbrPill(texPill.right() + 8.0f, rowY, 110, rowH);
        p.setPen(pbr ? Qt::NoPen : QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(pbr ? UI::Theme::color(16, 185, 129, 180) : UI::Theme::color(30, 41, 59));
        p.drawRoundedRect(pbrPill, 4.0, 4.0);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(pbr ? Qt::white : UI::Theme::color(148, 163, 184));
        p.drawText(pbrPill, Qt::AlignCenter, UI::I18n::text(pbr ? "✓ PBR: ON" : "○ PBR: OFF"));

        // Row 2: Texture Quality
        rowY += rowH + 8.0f;
        std::string quality = node.getProperty("threed_texture_quality", "standard");
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(UI::Theme::color(56, 189, 248));
        p.drawText(QRectF(marginX, rowY, 80, rowH), Qt::AlignVCenter | Qt::AlignLeft, UI::I18n::text("Quality:"));

        float qx = marginX + 85.0f;
        for (const auto &q : {std::string("standard"), std::string("detailed")}) {
            QRectF qr(qx, rowY, 70, rowH);
            bool isQ = (quality == q);
            p.setPen(isQ ? Qt::NoPen : QPen(UI::Theme::color(51, 65, 85), 1.0));
            p.setBrush(isQ ? UI::Theme::color(2, 132, 199) : UI::Theme::color(30, 41, 59));
            p.drawRoundedRect(qr, 3.0, 3.0);
            p.setFont(makeNodeFont(7.0f, isQ ? QFont::Bold : QFont::Normal));
            p.setPen(isQ ? Qt::white : UI::Theme::color(148, 163, 184));
            p.drawText(qr, Qt::AlignCenter, UI::I18n::text(QString::fromStdString(q)));
            qx += 74.0f;
        }

        // Row 3: Quad Mesh & Face Limit
        rowY += rowH + 8.0f;
        bool quad = node.getProperty("threed_quad_mesh", "false") == "true";
        QRectF quadPill(marginX, rowY, 110, rowH);
        p.setPen(quad ? Qt::NoPen : QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(quad ? UI::Theme::color(2, 132, 199) : UI::Theme::color(30, 41, 59));
        p.drawRoundedRect(quadPill, 4.0, 4.0);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(quad ? Qt::white : UI::Theme::color(148, 163, 184));
        p.drawText(quadPill, Qt::AlignCenter, UI::I18n::text(quad ? "✓ Quad Mesh" : "△ Triangles"));
    }

    // 4. Status Bar & Action Buttons (Bottom)
    float btmY = nh - bottomH - 8.0f;

    // Status & Progress row
    float progH = 18.0f;
    QRectF progR(10, btmY, contentW, progH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.drawRoundedRect(progR, 3.0, 3.0);

    bool isBusy = (status == "uploading" || status == "queued" || status == "running");
    if (isBusy && progress > 0) {
        QRectF fillR(11, btmY + 1.0f, (contentW - 2.0f) * std::clamp(progress / 100.0f, 0.05f, 1.0f),
                     progH - 2.0f);
        p.setPen(Qt::NoPen);
        p.setBrush(UI::Theme::color(2, 132, 199));
        p.drawRoundedRect(fillR, 2.0, 2.0);
    }
    p.setFont(makeNodeFont(7.0f, QFont::Bold));
    p.setPen(Qt::white);
    QString statusStr =
        isBusy ? QString("⏳ %1 (%2%)").arg(QString::fromStdString(status)).arg(progress)
               : (status == "success" ? "✓ 3D Model Ready"
                                      : (status == "failed" ? "⚠ Generation Failed" : "IDLE / Ready"));
    p.drawText(progR, Qt::AlignCenter, UI::I18n::text(statusStr));

    // Buttons Row
    float btnY = btmY + progH + 6.0f;
    float btnH = 28.0f;

    float genW = modelUrl.empty() ? contentW : (contentW - 8.0f) * 0.5f;
    QRectF genBtn(10, btnY, genW, btnH);
    p.setPen(Qt::NoPen);
    p.setBrush(isBusy ? UI::Theme::color(239, 68, 68) : UI::Theme::color(16, 185, 129));
    p.drawRoundedRect(genBtn, 5.0, 5.0);
    p.setFont(makeNodeFont(8.5f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(genBtn, Qt::AlignCenter, UI::I18n::text(isBusy ? "⏹ Cancel" : "✨ Generate 3D"));

    if (!modelUrl.empty()) {
        float inspectW = contentW - genW - 8.0f;
        QRectF inspectBtn(genBtn.right() + 8.0f, btnY, inspectW, btnH);
        p.setPen(QPen(UI::Theme::color(56, 189, 248), 1.0));
        p.setBrush(UI::Theme::color(30, 41, 59));
        p.drawRoundedRect(inspectBtn, 5.0, 5.0);
        p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
        p.setPen(UI::Theme::color(56, 189, 248));
        p.drawText(inspectBtn, Qt::AlignCenter, UI::I18n::text("🔍 3D Inspector"));
    }
}

} // namespace Rendering::Nodes
