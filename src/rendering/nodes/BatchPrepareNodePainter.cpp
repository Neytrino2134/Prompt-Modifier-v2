#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "core/batch/BatchPrepareNodeState.h"
#include "services/PreviewImageCache.h"
#include <QPainterPath>
#include <QFile>

namespace Rendering::Nodes {

void paintBatchPrepare(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const float nw = context.width;
    const float nh = context.height;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;

    Core::Batch::BatchPrepareNodeState state = Core::Batch::BatchPrepareNodeState::fromNode(node);

    // 1. Top Bar: Asset Base Name / Bake / Auto-Assign
    float topBarH = 26.0f;
    float topY = contentY;

    // Asset name badge
    QRectF nameBadge(10.0f, topY, 210.0f, topBarH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.drawRoundedRect(nameBadge, 4.0, 4.0);
    p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
    p.setPen(UI::Theme::color(148, 163, 184));
    p.drawText(nameBadge.adjusted(8, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, UI::I18n::text(QString("Base: %1").arg(state.assetBaseName.isEmpty() ? "Asset_Name" : state.assetBaseName)));

    // Auto-Assign toggle
    QRectF autoAssignBtn(228.0f, topY, 110.0f, topBarH);
    p.setPen(state.autoSendToViews ? Qt::NoPen : QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(state.autoSendToViews ? UI::Theme::color(16, 185, 129, 180) : UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(autoAssignBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
    p.setPen(state.autoSendToViews ? Qt::white : UI::Theme::color(148, 163, 184));
    p.drawText(autoAssignBtn, Qt::AlignCenter, UI::I18n::text(state.autoSendToViews ? "✓ Auto-Assign" : "○ Manual Assign"));

    // Bake button
    QRectF bakeBtn(nw - 130.0f, topY, 120.0f, topBarH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(bakeBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(56, 189, 248));
    p.drawText(bakeBtn, Qt::AlignCenter, UI::I18n::text("🔗 Bake & Disconnect"));

    // 2. 4 Columns
    float colGap = 8.0f;
    float colY = topY + topBarH + 8.0f;
    float colH = nh - colY - 12.0f;
    float colW = (contentW - 3.0f * colGap) / 4.0f;

    auto drawColumnFrame = [&](float x, const QString& title, const QColor& titleColor) -> QRectF {
        QRectF frame(x, colY, colW, colH);
        p.setPen(QPen(UI::Theme::color(43, 53, 72), 1.0));
        p.setBrush(UI::Theme::color(18, 24, 38));
        p.drawRoundedRect(frame, 6.0, 6.0);

        // Column header
        QRectF hdr(x, colY, colW, 24.0f);
        p.setPen(Qt::NoPen);
        p.setBrush(UI::Theme::color(24, 32, 47));
        p.drawRoundedRect(hdr, 6.0, 6.0);
        p.setFont(makeNodeFont(7.5f, QFont::Bold));
        p.setPen(titleColor);
        p.drawText(hdr.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, UI::I18n::text(title));
        return frame;
    };

    // ---- Column 1: Inputs ----
    float col1X = 10.0f;
    drawColumnFrame(col1X, QString("📥 Inputs (%1)").arg(state.inputImages.size()), UI::Theme::color(56, 189, 248));
    float c1BodyY = colY + 28.0f;

    // Upload / Paste buttons
    float btnH = 20.0f;
    QRectF uploadBtn(col1X + 6.0f, c1BodyY, (colW - 16.0f) * 0.5f, btnH);
    QRectF pasteBtn(uploadBtn.right() + 4.0f, c1BodyY, (colW - 16.0f) * 0.5f, btnH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(uploadBtn, 3.0, 3.0);
    p.drawRoundedRect(pasteBtn, 3.0, 3.0);
    p.setFont(makeNodeFont(6.5f, QFont::DemiBold));
    p.setPen(UI::Theme::color(226, 232, 240));
    p.drawText(uploadBtn, Qt::AlignCenter, UI::I18n::text("📂 Add"));
    p.drawText(pasteBtn, Qt::AlignCenter, UI::I18n::text("📋 Paste"));

    // Input Thumbnails List
    float listY = c1BodyY + btnH + 6.0f;
    float listH = colH - (listY - colY) - 6.0f;
    if (state.inputImages.isEmpty()) {
        p.setFont(makeNodeFont(7.0f, QFont::Normal));
        p.setPen(UI::Theme::color(100, 116, 139));
        p.drawText(QRectF(col1X + 6.0f, listY, colW - 12.0f, listH), Qt::AlignCenter, UI::I18n::text("No input images.\nDrop or connect."));
    } else {
        float thumbH = 64.0f;
        int first=std::clamp(QString::fromStdString(node.getProperty("batch_input_scroll","0")).toInt(),0,std::max(0,int(state.inputImages.size())-4));
        int maxVisible = std::min(first+4, static_cast<int>(state.inputImages.size()));
        for (int i = first; i < maxVisible; ++i) {
            float ty = listY + (i-first) * (thumbH + 4.0f);
            if (ty + thumbH > colY + colH - 4.0f) break;
            QRectF tr(col1X + 6.0f, ty, colW - 12.0f, thumbH);
            bool isSelected = (i == state.selectedInputIndex);

            p.setPen(isSelected ? QPen(UI::Theme::color(56, 189, 248), 1.5) : QPen(UI::Theme::color(51, 65, 85), 1.0));
            p.setBrush(UI::Theme::color(15, 23, 42));
            p.drawRoundedRect(tr, 4.0, 4.0);

            const QString path = state.inputImages[i];
            if (QFile::exists(path)) {
                QImage img=Services::PreviewImageCache::instance().get(path,192);
                if (!img.isNull()) {
                    QRectF imgRect = tr.adjusted(3, 3, -3, -3);
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(imgRect, 3.0, 3.0);
                    p.setClipPath(clip);
                    p.drawImage(imgRect, img.scaled(imgRect.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                    p.restore();
                }
            }
        }
    }

    // ---- Column 2: Slice ----
    float col2X = col1X + colW + colGap;
    drawColumnFrame(col2X, QString("✂️ Slice (%1)").arg(state.gridConfig.preset), UI::Theme::color(245, 158, 11));
    float c2BodyY = colY + 28.0f;

    // Preset Pills: 2x2, 1x4, 1x3, 1x2
    const QStringList presets = {"2x2", "1x4", "1x3", "1x2"};
    float pillW = (colW - 16.0f) * 0.5f;
    float pillH = 18.0f;
    for (int i = 0; i < presets.size(); ++i) {
        float px = col2X + 6.0f + (i % 2) * (pillW + 4.0f);
        float py = c2BodyY + (i / 2) * (pillH + 4.0f);
        QRectF pr(px, py, pillW, pillH);
        bool isActive = (state.gridConfig.preset == presets[i]);

        p.setPen(isActive ? Qt::NoPen : QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(isActive ? UI::Theme::color(245, 158, 11) : UI::Theme::color(30, 41, 59));
        p.drawRoundedRect(pr, 3.0, 3.0);
        p.setFont(makeNodeFont(6.5f, isActive ? QFont::Bold : QFont::Normal));
        p.setPen(isActive ? Qt::white : UI::Theme::color(203, 213, 225));
        p.drawText(pr, Qt::AlignCenter, UI::I18n::text(presets[i]));
    }

    // Gutter info
    float infoY = c2BodyY + 2 * (pillH + 4.0f) + 4.0f;
    p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(148, 163, 184));
    p.drawText(QRectF(col2X + 6.0f, infoY, colW - 12.0f, 16.0f), Qt::AlignVCenter | Qt::AlignLeft, UI::I18n::text(QString("Grid: %1×%2  Gutter: %3px").arg(state.gridConfig.cols).arg(state.gridConfig.rows).arg(state.gridConfig.borderWidth)));

    // Slicing Action Buttons
    float actionBtnY = infoY + 22.0f;
    QRectF sliceCurrentBtn(col2X + 6.0f, actionBtnY, colW - 12.0f, 24.0f);
    p.setPen(Qt::NoPen);
    p.setBrush(UI::Theme::color(217, 119, 6)); // Amber
    p.drawRoundedRect(sliceCurrentBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(7.0f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(sliceCurrentBtn, Qt::AlignCenter, UI::I18n::text("✂️ Slice Current"));

    QRectF sliceAllBtn(col2X + 6.0f, actionBtnY + 28.0f, colW - 12.0f, 22.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(sliceAllBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(245, 158, 11));
    p.drawText(sliceAllBtn, Qt::AlignCenter, UI::I18n::text("⚡ Slice All Batch"));

    // Slices preview strip
    float sliceListY = actionBtnY + 56.0f;
    float sliceListH = colH - (sliceListY - colY) - 6.0f;
    if (state.slicedImages.isEmpty()) {
        p.setFont(makeNodeFont(6.5f, QFont::Normal));
        p.setPen(UI::Theme::color(100, 116, 139));
        p.drawText(QRectF(col2X + 6.0f, sliceListY, colW - 12.0f, sliceListH), Qt::AlignCenter, UI::I18n::text("No slices.\nClick 'Slice Current'."));
    } else {
        int count = std::min(4, static_cast<int>(state.slicedImages.size()));
        float sW = (colW - 16.0f) * 0.5f;
        float sH = 46.0f;
        for (int i = 0; i < count; ++i) {
            float sx = col2X + 6.0f + (i % 2) * (sW + 4.0f);
            float sy = sliceListY + (i / 2) * (sH + 4.0f);
            QRectF sr(sx, sy, sW, sH);
            p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
            p.setBrush(UI::Theme::color(15, 23, 42));
            p.drawRoundedRect(sr, 3.0, 3.0);

            const int firstSlice=std::clamp(QString::fromStdString(node.getProperty("batch_slice_scroll","0")).toInt(),0,std::max(0,int(state.slicedImages.size())-4));
            const QString sp = state.slicedImages[firstSlice+i];
            if (QFile::exists(sp)) {
                QImage simg=Services::PreviewImageCache::instance().get(sp,128);
                if (!simg.isNull()) {
                    QRectF imgR = sr.adjusted(2, 2, -2, -2);
                    p.save();
                    QPainterPath clip;
                    clip.addRoundedRect(imgR, 2.0, 2.0);
                    p.setClipPath(clip);
                    p.drawImage(imgR, simg.scaled(imgR.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                    p.restore();
                }
            }
        }
    }

    // ---- Column 3: Views ----
    float col3X = col2X + colW + colGap;
    drawColumnFrame(col3X, "👁️ Active Views", UI::Theme::color(16, 185, 129));
    float c3BodyY = colY + 28.0f;

    const struct { QString slot; QString label; QString path; bool muted; } viewSlots[4] = {
        {"front", "Front", state.activeViews.front, state.mutedViews.front},
        {"back", "Back", state.activeViews.back, state.mutedViews.back},
        {"left", "Left", state.activeViews.left, state.mutedViews.left},
        {"right", "Right", state.activeViews.right, state.mutedViews.right}
    };

    float vSlotH = 68.0f;
    for (int i = 0; i < 4; ++i) {
        float vy = c3BodyY + i * (vSlotH + 4.0f);
        QRectF vr(col3X + 6.0f, vy, colW - 12.0f, vSlotH);

        p.setPen(viewSlots[i].muted ? QPen(UI::Theme::color(71, 85, 105), 1.0, Qt::DashLine) : QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(viewSlots[i].muted ? UI::Theme::color(15, 23, 42, 160) : UI::Theme::color(15, 23, 42));
        p.drawRoundedRect(vr, 4.0, 4.0);

        // Slot title & mute indicator
        QRectF vTitleR(col3X + 10.0f, vy + 2.0f, 60.0f, 16.0f);
        p.setFont(makeNodeFont(6.5f, QFont::DemiBold));
        p.setPen(viewSlots[i].muted ? UI::Theme::color(148, 163, 184) : UI::Theme::color(56, 189, 248));
        p.drawText(vTitleR, Qt::AlignVCenter | Qt::AlignLeft, UI::I18n::text(viewSlots[i].label));

        // Mute toggle pill [ 👁 / 🚫 ]
        QRectF mutePill(vr.right() - 28.0f, vy + 3.0f, 24.0f, 14.0f);
        p.setPen(Qt::NoPen);
        p.setBrush(viewSlots[i].muted ? UI::Theme::color(239, 68, 68, 160) : UI::Theme::color(30, 41, 59));
        p.drawRoundedRect(mutePill, 3.0, 3.0);
        p.setFont(makeNodeFont(6.0f, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(mutePill, Qt::AlignCenter, UI::I18n::text(viewSlots[i].muted ? "🚫" : "👁"));

        // Thumbnail if available
        if (!viewSlots[i].path.isEmpty() && QFile::exists(viewSlots[i].path)) {
            QImage vthumb=Services::PreviewImageCache::instance().get(viewSlots[i].path,192);
            if (!vthumb.isNull()) {
                QRectF thumbR(vr.left() + 4.0f, vy + 18.0f, vr.width() - 8.0f, vSlotH - 22.0f);
                p.save();
                QPainterPath clip;
                clip.addRoundedRect(thumbR, 3.0, 3.0);
                p.setClipPath(clip);
                if (viewSlots[i].muted) p.setOpacity(0.4);
                p.drawImage(thumbR, vthumb.scaled(thumbR.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
                p.restore();
            }
        } else {
            p.setFont(makeNodeFont(6.5f, QFont::Normal));
            p.setPen(UI::Theme::color(71, 85, 105));
            p.drawText(QRectF(vr.left() + 4.0f, vy + 24.0f, vr.width() - 8.0f, 30.0f), Qt::AlignCenter, UI::I18n::text("(empty slot)"));
        }
    }

    // Save as Pack button at bottom of Column 3
    float addPackBtnY = c3BodyY + 4 * (vSlotH + 4.0f) + 4.0f;
    if (addPackBtnY + 22.0f <= colY + colH) {
        QRectF addPackBtn(col3X + 6.0f, addPackBtnY, colW - 12.0f, 22.0f);
        p.setPen(Qt::NoPen);
        p.setBrush(UI::Theme::color(16, 185, 129)); // Emerald
        p.drawRoundedRect(addPackBtn, 4.0, 4.0);
        p.setFont(makeNodeFont(7.0f, QFont::Bold));
        p.setPen(Qt::white);
        p.drawText(addPackBtn, Qt::AlignCenter, UI::I18n::text("➕ Save as Pack"));
    }

    // ---- Column 4: Packs & 3D Batch ----
    float col4X = col3X + colW + colGap;
    drawColumnFrame(col4X, QString("📦 Packs (%1)").arg(state.packs.size()), UI::Theme::color(168, 85, 247));
    float c4BodyY = colY + 28.0f;

    // Pack selection quick buttons: All / None / Invert
    float qbW = (colW - 20.0f) / 3.0f;
    float qbH = 16.0f;
    const QStringList qbLabels = {"All", "None", "Invert"};
    for (int i = 0; i < 3; ++i) {
        QRectF qbr(col4X + 6.0f + i * (qbW + 4.0f), c4BodyY, qbW, qbH);
        p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
        p.setBrush(UI::Theme::color(30, 41, 59));
        p.drawRoundedRect(qbr, 2.0, 2.0);
        p.setFont(makeNodeFont(6.0f, QFont::Normal));
        p.setPen(UI::Theme::color(203, 213, 225));
        p.drawText(qbr, Qt::AlignCenter, UI::I18n::text(qbLabels[i]));
    }

    // Packs List
    float pListY = c4BodyY + qbH + 6.0f;
    float pListH = colH - (pListY - colY) - 62.0f;
    QRectF pListFrame(col4X + 4.0f, pListY, colW - 8.0f, pListH);
    p.setPen(QPen(UI::Theme::color(30, 41, 59), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.drawRoundedRect(pListFrame, 4.0, 4.0);

    if (state.packs.empty()) {
        p.setFont(makeNodeFont(6.5f, QFont::Normal));
        p.setPen(UI::Theme::color(100, 116, 139));
        p.drawText(pListFrame, Qt::AlignCenter, UI::I18n::text("No packs yet.\nClick 'Save as Pack'."));
    } else {
        float packItemH = 26.0f;
        int first=std::clamp(QString::fromStdString(node.getProperty("batch_pack_scroll","0")).toInt(),0,std::max(0,int(state.packs.size())-6));
        int maxPacks = std::min(first+6, static_cast<int>(state.packs.size()));
        for (int i = first; i < maxPacks; ++i) {
            float py = pListY + 4.0f + (i-first) * (packItemH + 2.0f);
            if (py + packItemH > pListY + pListH - 2.0f) break;
            QRectF pr(col4X + 6.0f, py, colW - 12.0f, packItemH);
            const auto& pk = state.packs[i];
            bool isActive = (pk.id == state.activePackId);

            p.setPen(isActive ? QPen(UI::Theme::color(168, 85, 247), 1.5) : QPen(UI::Theme::color(51, 65, 85), 1.0));
            p.setBrush(isActive ? UI::Theme::color(30, 27, 75) : UI::Theme::color(24, 32, 47));
            p.drawRoundedRect(pr, 3.0, 3.0);

            // Checkbox
            QRectF chkR(pr.left() + 4.0f, py + 5.0f, 14.0f, 14.0f);
            p.setPen(QPen(UI::Theme::color(148, 163, 184), 1.0));
            p.setBrush(pk.enabled ? UI::Theme::color(16, 185, 129) : UI::Theme::color(15, 23, 42));
            p.drawRoundedRect(chkR, 2.0, 2.0);
            if (pk.enabled) {
                p.setFont(makeNodeFont(7.0f, QFont::Bold));
                p.setPen(Qt::white);
                p.drawText(chkR, Qt::AlignCenter, UI::I18n::text("✓"));
            }

            // Pack name
            QRectF nameR(pr.left() + 22.0f, py, colW - 55.0f, packItemH);
            p.setFont(makeNodeFont(6.5f, isActive ? QFont::Bold : QFont::Normal));
            p.setPen(isActive ? UI::Theme::color(243, 232, 255) : UI::Theme::color(203, 213, 225));
            p.drawText(nameR, Qt::AlignVCenter | Qt::AlignLeft, pk.name);

            // Status badge
            QColor badgeBg = (pk.status == "success") ? UI::Theme::color(16, 185, 129)
                : (pk.status == "running" || pk.status == "uploading") ? UI::Theme::color(2, 132, 199)
                : (pk.status == "failed") ? UI::Theme::color(239, 68, 68) : UI::Theme::color(71, 85, 105);
            QRectF statusBadge(pr.right() - 26.0f, py + 6.0f, 22.0f, 14.0f);
            p.setPen(Qt::NoPen);
            p.setBrush(badgeBg);
            p.drawRoundedRect(statusBadge, 3.0, 3.0);
            p.setFont(makeNodeFont(5.5f, QFont::Bold));
            p.setPen(Qt::white);
            p.drawText(statusBadge, Qt::AlignCenter, UI::I18n::text((pk.status == "success") ? "3D" : (pk.status == "failed") ? "ERR" : "RDY"));
        }
    }

    // Bottom Actions: ZIP export & 3D Batch start/stop
    float btmActionY = colY + colH - 52.0f;
    QRectF zipBtn(col4X + 6.0f, btmActionY, colW - 12.0f, 22.0f);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.drawRoundedRect(zipBtn, 3.0, 3.0);
    p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(226, 232, 240));
    p.drawText(zipBtn, Qt::AlignCenter, UI::I18n::text("📦 Export ZIP"));

    QRectF batchBtn(col4X + 6.0f, btmActionY + 26.0f, colW - 12.0f, 24.0f);
    p.setPen(Qt::NoPen);
    p.setBrush(state.isBatchRunning ? UI::Theme::color(239, 68, 68) : UI::Theme::color(147, 51, 234));
    p.drawRoundedRect(batchBtn, 4.0, 4.0);
    p.setFont(makeNodeFont(7.5f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(batchBtn, Qt::AlignCenter, UI::I18n::text(state.isBatchRunning ? QString("Stop (%1/%2)").arg(state.batchProgressCompleted).arg(state.batchProgressTotal) : "Run / Resume 3D"));
}

} // namespace Rendering::Nodes
