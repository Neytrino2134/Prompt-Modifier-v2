#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "services/GlbModelLoader.h"
#include <QPainterPath>
#include <QFile>
#include <QFileInfo>

namespace Rendering::Nodes {

void paintThreeDGenerator(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const auto* textController = context.textController;
    const float nh = context.height;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;

    std::string mode = node.getProperty("threed_mode", "multiview_to_3d");
    std::string version = node.getProperty("threed_model_version", "v2.5-20250123");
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
    p.setPen(isMulti ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(isMulti ? QColor(2, 132, 199) : QColor(30, 41, 59));
    p.drawRoundedRect(multiRect, 4.0, 4.0);
    p.setFont(makeNodeFont(7.5f, isMulti ? QFont::Bold : QFont::Normal));
    p.setPen(isMulti ? Qt::white : QColor(148, 163, 184));
    p.drawText(multiRect, Qt::AlignCenter, "⬚ Multiview");

    // Single Pill
    QRectF singleRect(multiRect.right() + 4.0f, contentY, 74.0f, topBarH);
    bool isSingle = !isMulti;
    p.setPen(isSingle ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(isSingle ? QColor(2, 132, 199) : QColor(30, 41, 59));
    p.drawRoundedRect(singleRect, 4.0, 4.0);
    p.setFont(makeNodeFont(7.5f, isSingle ? QFont::Bold : QFont::Normal));
    p.setPen(isSingle ? Qt::white : QColor(148, 163, 184));
    p.drawText(singleRect, Qt::AlignCenter, "🖼️ Single");

    // Version Pill
    float verW = 60.0f;
    QRectF verRect(10 + contentW - verW, contentY, verW, topBarH);
    p.setPen(QPen(QColor(71, 85, 105), 1.0));
    p.setBrush(QColor(15, 23, 42));
    p.drawRoundedRect(verRect, 4.0, 4.0);
    p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
    p.setPen(QColor(56, 189, 248));
    p.drawText(verRect, Qt::AlignCenter, version.find("2.5") != std::string::npos ? "v2.5" : "v2.0");

    // 2. Navigation Tabs (3D Preview / Rendered / Settings)
    float tabY = contentY + topBarH + 6.0f;
    float tabH = 24.0f;
    float tabW = (contentW - 8.0f) / 3.0f;

    struct TabItem { std::string id; QString label; };
    TabItem tabs[3] = {
        {"preview3d", "📦 3D Preview"},
        {"rendered", "🎬 Rendered"},
        {"settings", "⚙️ Settings"}
    };

    for (int t = 0; t < 3; ++t) {
        QRectF tr(10 + t * (tabW + 4.0f), tabY, tabW, tabH);
        bool isActive = (activeTab == tabs[t].id);
        p.setPen(isActive ? Qt::NoPen : QPen(QColor(43, 58, 80), 1.0));
        p.setBrush(isActive ? QColor(14, 165, 233) : QColor(19, 27, 41));
        p.drawRoundedRect(tr, 4.0, 4.0);
        p.setFont(makeNodeFont(7.5f, isActive ? QFont::Bold : QFont::Normal));
        p.setPen(isActive ? Qt::white : QColor(148, 163, 184));
        p.drawText(tr, Qt::AlignCenter, tabs[t].label);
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

            struct SlotInfo { std::string key; QString title; int row; int col; bool required; };
            SlotInfo slotInfos[4] = {
                {"front", "FRONT (Req)", 0, 0, true},
                {"left", "LEFT", 0, 1, false},
                {"back", "BACK", 1, 0, false},
                {"right", "RIGHT", 1, 1, false}
            };

            for (const auto& s : slotInfos) {
                float sx = 10 + s.col * (slotW + 6.0f);
                float sy = bodyY + s.row * (slotH + 6.0f);
                QRectF sr(sx, sy, slotW, slotH);

                p.setPen(QPen(s.required ? QColor(2, 132, 199, 120) : QColor(51, 65, 85), 1.0, s.required ? Qt::SolidLine : Qt::DashLine));
                p.setBrush(QColor(15, 23, 42));
                p.drawRoundedRect(sr, 4.0, 4.0);

                // Slot badge
                QRectF badgeR(sx + 4.0f, sy + 3.0f, slotW - 8.0f, 14.0f);
                p.setFont(makeNodeFont(6.5f, QFont::Bold));
                p.setPen(s.required ? QColor(56, 189, 248) : QColor(148, 163, 184));
                p.drawText(badgeR, Qt::AlignLeft | Qt::AlignVCenter, s.title);

                std::string path = node.getProperty("threed_" + s.key + "_path", "");
                if (path.empty() && s.key == "front") {
                    path = node.getImagePathA();
                }

                if (!path.empty() && QFile::exists(QString::fromStdString(path))) {
                    QImage thumb(QString::fromStdString(path));
                    if (!thumb.isNull()) {
                        QRectF thumbR(sx + 4.0f, sy + 18.0f, slotW - 8.0f, slotH - 22.0f);
                        p.save();
                        QPainterPath clip;
                        clip.addRoundedRect(thumbR, 3.0, 3.0);
                        p.setClipPath(clip);
                        QImage scaled = thumb.scaled(thumbR.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                        QRectF tr(
                            thumbR.x() + (thumbR.width() - scaled.width()) * 0.5f,
                            thumbR.y() + (thumbR.height() - scaled.height()) * 0.5f,
                            scaled.width(), scaled.height()
                        );
                        p.drawImage(tr, scaled);
                        p.restore();

                        // Clear button [x]
                        QRectF clrR(sx + slotW - 16.0f, sy + 3.0f, 13.0f, 13.0f);
                        p.setPen(Qt::NoPen);
                        p.setBrush(QColor(239, 68, 68, 160));
                        p.drawRoundedRect(clrR, 2.0, 2.0);
                        p.setPen(Qt::white);
                        p.setFont(makeNodeFont(6.0f, QFont::Bold));
                        p.drawText(clrR, Qt::AlignCenter, "×");
                    }
                } else {
                    p.setFont(makeNodeFont(7.0f));
                    p.setPen(QColor(100, 116, 139));
                    p.drawText(QRectF(sx, sy + 16.0f, slotW, slotH - 16.0f), Qt::AlignCenter, "+ Click / Drop");
                }
            }
        } else {
            // Single Image Slot
            p.setPen(QPen(QColor(2, 132, 199, 120), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(slotsArea, 5.0, 5.0);

            std::string path = node.getProperty("threed_front_path", node.getImagePathA());
            if (!path.empty() && QFile::exists(QString::fromStdString(path))) {
                QImage thumb(QString::fromStdString(path));
                if (!thumb.isNull()) {
                    QRectF thumbR = slotsArea.adjusted(6, 6, -6, -6);
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(thumbR, 4.0, 4.0);
                    p.setClipPath(clip);
                    QImage scaled = thumb.scaled(thumbR.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    QRectF tr(
                        thumbR.x() + (thumbR.width() - scaled.width()) * 0.5f,
                        thumbR.y() + (thumbR.height() - scaled.height()) * 0.5f,
                        scaled.width(), scaled.height()
                    );
                    p.drawImage(tr, scaled);
                    p.restore();
                }
            } else {
                p.setFont(makeNodeFont(8.0f));
                p.setPen(QColor(100, 116, 139));
                p.drawText(slotsArea, Qt::AlignCenter, "📷 Primary Input Image\nDrop image file or connect upstream Image port");
            }
        }

        // Prompt Box Area (renderNodeTextField)
        renderNodeTextField(p, node, "threed_prompt", textController);
    } else if (activeTab == "rendered") {
        // Turntable rendered image preview
        QRectF renderArea(10, bodyY, contentW, tabBodyH);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(15, 23, 42));
        p.drawRoundedRect(renderArea, 5.0, 5.0);

        std::string outImg = node.getOutputImagePath();
        if (!outImg.empty() && QFile::exists(QString::fromStdString(outImg))) {
            QImage img(QString::fromStdString(outImg));
            if (!img.isNull()) {
                p.save();
                QPainterPath clip;
                clip.addRoundedRect(renderArea.adjusted(2, 2, -2, -2), 4.0, 4.0);
                p.setClipPath(clip);
                QImage scaled = img.scaled(renderArea.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                QRectF tr(
                    renderArea.x() + (renderArea.width() - scaled.width()) * 0.5f,
                    renderArea.y() + (renderArea.height() - scaled.height()) * 0.5f,
                    scaled.width(), scaled.height()
                );
                p.drawImage(tr, scaled);
                p.restore();
            }
        } else {
            p.setFont(makeNodeFont(8.0f));
            p.setPen(QColor(100, 116, 139));
            p.drawText(renderArea, Qt::AlignCenter, "🎬 Turntable Render\nGenerates along with 3D mesh");
        }
    } else if (activeTab == "settings") {
        // Settings parameters panel
        QRectF setArea(10, bodyY, contentW, tabBodyH);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(15, 23, 42));
        p.drawRoundedRect(setArea, 5.0, 5.0);

        float rowY = bodyY + 8.0f;
        float rowH = 22.0f;
        float marginX = 18.0f;

        // Row 1: Texture & PBR
        bool texture = node.getProperty("threed_texture", "true") == "true";
        bool pbr = node.getProperty("threed_pbr", "true") == "true";

        QRectF texPill(marginX, rowY, 110, rowH);
        p.setPen(texture ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(texture ? QColor(16, 185, 129, 180) : QColor(30, 41, 59));
        p.drawRoundedRect(texPill, 4.0, 4.0);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(texture ? Qt::white : QColor(148, 163, 184));
        p.drawText(texPill, Qt::AlignCenter, texture ? "✓ Texture: ON" : "○ Texture: OFF");

        QRectF pbrPill(texPill.right() + 8.0f, rowY, 110, rowH);
        p.setPen(pbr ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(pbr ? QColor(16, 185, 129, 180) : QColor(30, 41, 59));
        p.drawRoundedRect(pbrPill, 4.0, 4.0);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(pbr ? Qt::white : QColor(148, 163, 184));
        p.drawText(pbrPill, Qt::AlignCenter, pbr ? "✓ PBR: ON" : "○ PBR: OFF");

        // Row 2: Texture Quality
        rowY += rowH + 8.0f;
        std::string quality = node.getProperty("threed_texture_quality", "standard");
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(QColor(56, 189, 248));
        p.drawText(QRectF(marginX, rowY, 80, rowH), Qt::AlignVCenter | Qt::AlignLeft, "Quality:");

        float qx = marginX + 85.0f;
        for (const auto& q : {std::string("standard"), std::string("detailed")}) {
            QRectF qr(qx, rowY, 70, rowH);
            bool isQ = (quality == q);
            p.setPen(isQ ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(isQ ? QColor(2, 132, 199) : QColor(30, 41, 59));
            p.drawRoundedRect(qr, 3.0, 3.0);
            p.setFont(makeNodeFont(7.0f, isQ ? QFont::Bold : QFont::Normal));
            p.setPen(isQ ? Qt::white : QColor(148, 163, 184));
            p.drawText(qr, Qt::AlignCenter, QString::fromStdString(q));
            qx += 74.0f;
        }

        // Row 3: Quad Mesh & Face Limit
        rowY += rowH + 8.0f;
        bool quad = node.getProperty("threed_quad_mesh", "false") == "true";
        QRectF quadPill(marginX, rowY, 110, rowH);
        p.setPen(quad ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(quad ? QColor(2, 132, 199) : QColor(30, 41, 59));
        p.drawRoundedRect(quadPill, 4.0, 4.0);
        p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
        p.setPen(quad ? Qt::white : QColor(148, 163, 184));
        p.drawText(quadPill, Qt::AlignCenter, quad ? "✓ Quad Mesh" : "△ Triangles");
    }

    // 4. Status Bar & Action Buttons (Bottom)
    float btmY = nh - bottomH - 8.0f;

    // Status & Progress row
    float progH = 18.0f;
    QRectF progR(10, btmY, contentW, progH);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(15, 23, 42));
    p.drawRoundedRect(progR, 3.0, 3.0);

    bool isBusy = (status == "uploading" || status == "queued" || status == "running");
    if (isBusy && progress > 0) {
        QRectF fillR(11, btmY + 1.0f, (contentW - 2.0f) * std::clamp(progress / 100.0f, 0.05f, 1.0f), progH - 2.0f);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(2, 132, 199));
        p.drawRoundedRect(fillR, 2.0, 2.0);
    }
    p.setFont(makeNodeFont(7.0f, QFont::Bold));
    p.setPen(Qt::white);
    QString statusStr = isBusy ? QString("⏳ %1 (%2%)").arg(QString::fromStdString(status)).arg(progress) :
                        (status == "success" ? "✓ 3D Model Ready" :
                        (status == "failed" ? "⚠ Generation Failed" : "IDLE / Ready"));
    p.drawText(progR, Qt::AlignCenter, statusStr);

    // Buttons Row
    float btnY = btmY + progH + 6.0f;
    float btnH = 28.0f;

    float genW = modelUrl.empty() ? contentW : (contentW - 8.0f) * 0.5f;
    QRectF genBtn(10, btnY, genW, btnH);
    p.setPen(Qt::NoPen);
    p.setBrush(isBusy ? QColor(239, 68, 68) : QColor(16, 185, 129));
    p.drawRoundedRect(genBtn, 5.0, 5.0);
    p.setFont(makeNodeFont(8.5f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(genBtn, Qt::AlignCenter, isBusy ? "⏹ Cancel" : "✨ Generate 3D");

    if (!modelUrl.empty()) {
        float inspectW = contentW - genW - 8.0f;
        QRectF inspectBtn(genBtn.right() + 8.0f, btnY, inspectW, btnH);
        p.setPen(QPen(QColor(56, 189, 248), 1.0));
        p.setBrush(QColor(30, 41, 59));
        p.drawRoundedRect(inspectBtn, 5.0, 5.0);
        p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
        p.setPen(QColor(56, 189, 248));
        p.drawText(inspectBtn, Qt::AlignCenter, "🔍 3D Inspector");
    }
}

void paintThreeDViewer(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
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
    p.setBrush(QColor(2, 132, 199));
    p.drawRoundedRect(openBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
    p.setPen(Qt::white);
    p.drawText(openBtn, Qt::AlignCenter, "📂 Open GLB");
    curX += 84.0f;

    // Samples button
    QRectF samplesBtn(curX, contentY, 74, barH);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(30, 41, 59));
    p.drawRoundedRect(samplesBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(7.5f, QFont::Normal));
    p.setPen(QColor(226, 232, 240));
    p.drawText(samplesBtn, Qt::AlignCenter, "📦 Samples ▾");
    curX += 78.0f;

    // Auto-Rotate Toggle Pill
    QRectF autoBtn(curX, contentY, 32, barH);
    p.setPen(autoRotate ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(autoRotate ? QColor(14, 165, 233) : QColor(30, 41, 59));
    p.drawRoundedRect(autoBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f));
    p.setPen(Qt::white);
    p.drawText(autoBtn, Qt::AlignCenter, "🔄");
    curX += 36.0f;

    // Reset Camera Button
    QRectF resetBtn(curX, contentY, 32, barH);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(30, 41, 59));
    p.drawRoundedRect(resetBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f));
    p.setPen(QColor(226, 232, 240));
    p.drawText(resetBtn, Qt::AlignCenter, "👁");
    curX += 36.0f;

    // Snapshot Button
    QRectF snapBtn(curX, contentY, 32, barH);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(30, 41, 59));
    p.drawRoundedRect(snapBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(8.0f));
    p.setPen(QColor(56, 189, 248));
    p.drawText(snapBtn, Qt::AlignCenter, "📸");

    // Right-side filename badge
    if (!fileName.empty()) {
        float nameW = std::min(110.0f, (10 + contentW) - (curX + 38.0f));
        if (nameW > 30.0f) {
            QRectF nameBox(10 + contentW - nameW, contentY, nameW, barH);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 23, 42));
            p.drawRoundedRect(nameBox, 3.0, 3.0);
            p.setFont(makeNodeFont(6.5f));
            p.setPen(QColor(56, 189, 248));
            p.drawText(nameBox.adjusted(4, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, QString::fromStdString(fileName));
        }
    }

    // 2. Main 3D Viewport Box
    float vpY = contentY + barH + 6.0f;
    float bottomRowH = 32.0f;
    float vpH = nh - vpY - bottomRowH - 12.0f;
    QRectF vpRect(10, vpY, contentW, vpH);

    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(QString::fromStdString(bgHex)));
    p.drawRoundedRect(vpRect, 6.0, 6.0);

    // Render 3D Model with GlbModelLoader!
    Services::GlbRenderOptions opt;
    opt.width = static_cast<int>(contentW);
    opt.height = static_cast<int>(vpH);
    opt.yaw = yaw;
    opt.pitch = pitch;
    opt.distance = distance;
    opt.backgroundColor = QColor(QString::fromStdString(bgHex));
    opt.wireframe = wireframe;
    opt.exposure = exposure;
    opt.meshColor = QColor(0, 210, 255);

    auto mesh = Services::GlbModelLoader::instance().loadModel(QString::fromStdString(modelUrl));
    if (mesh && !mesh->vertices.empty()) {
        QImage renderImg = Services::GlbModelLoader::renderMesh(*mesh, opt);
        if (!renderImg.isNull()) {
            p.save();
            QPainterPath clip;
            clip.addRoundedRect(vpRect.adjusted(1, 1, -1, -1), 5.0, 5.0);
            p.setClipPath(clip);
            p.drawImage(vpRect, renderImg);

            // Overlay camera interaction hint
            p.setFont(makeNodeFont(6.5f));
            p.setPen(QColor(148, 163, 184, 160));
            p.drawText(vpRect.adjusted(0, 0, 0, -6), Qt::AlignBottom | Qt::AlignHCenter, "Drag to Orbit • Wheel to Zoom");
            p.restore();
        }
    } else {
        p.setFont(makeNodeFont(8.0f));
        p.setPen(QColor(100, 116, 139));
        p.drawText(vpRect, Qt::AlignCenter, "📦 3D GLB Viewport\nDrop .GLB file or connect from 3D Generator\nClick [📂 Open GLB] or [📦 Samples]");
    }

    // 3. Bottom Bar: Color Swatches & Wireframe Toggle & Inspector
    float btmY = vpRect.bottom() + 6.0f;
    float swatchX = 14.0f;
    const char* colors[] = {"#1e293b", "#0f172a", "#000000", "#374151", "#f8fafc"};
    for (const char* c : colors) {
        QRectF sw(swatchX, btmY + 4.0f, 18.0f, 18.0f);
        bool isCur = (bgHex == c);
        p.setPen(isCur ? QPen(QColor(0, 210, 255), 1.8) : QPen(QColor(71, 85, 105), 1.0));
        p.setBrush(QColor(c));
        p.drawEllipse(sw);
        swatchX += 24.0f;
    }

    // Wireframe toggle
    QRectF wireR(swatchX + 6.0f, btmY + 2.0f, 76.0f, 22.0f);
    p.setPen(wireframe ? Qt::NoPen : QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(wireframe ? QColor(2, 132, 199) : QColor(30, 41, 59));
    p.drawRoundedRect(wireR, 3.0, 3.0);
    p.setFont(makeNodeFont(7.0f, wireframe ? QFont::Bold : QFont::Normal));
    p.setPen(wireframe ? Qt::white : QColor(148, 163, 184));
    p.drawText(wireR, Qt::AlignCenter, wireframe ? "✓ Wireframe" : "🕸 Wireframe");

    // Modal Inspector button
    float modalW = 86.0f;
    QRectF modalBtn(10 + contentW - modalW, btmY + 2.0f, modalW, 22.0f);
    p.setPen(QPen(QColor(56, 189, 248), 1.0));
    p.setBrush(QColor(30, 41, 59));
    p.drawRoundedRect(modalBtn, 3.0, 3.0);
    p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
    p.setPen(QColor(56, 189, 248));
    p.drawText(modalBtn, Qt::AlignCenter, "🖥️ Inspector");
}

} // namespace Rendering::Nodes
