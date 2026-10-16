#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "services/PreviewImageCache.h"
#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include <QPainterPath>
#include <QFile>

namespace Rendering::Nodes {

void paintComfyWorkflow(const NodePaintContext &context) {
    auto &p = context.painter;
    const auto &node = context.node;
    const float nh = context.height;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;

    std::string wfName = node.getProperty("comfy_workflow_name", "");
    if (wfName.empty())
        wfName = "No Workflow Loaded";

    float barH = 24.0f;
    QRectF barRect(10, contentY, contentW, barH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.drawRoundedRect(barRect, 4.0, 4.0);

    p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(56, 189, 248));
    p.drawText(QRectF(16, contentY, contentW - 70.0f, barH), Qt::AlignVCenter | Qt::AlignLeft, UI::I18n::text(QString::fromStdString(wfName)));

    // Status Pill on top-right of bar
    std::string status = node.getProperty("comfy_status", "idle");
    QColor stBg = (status == "running" || node.isGenerating())  ? UI::Theme::color(2, 132, 199)
                  : (status == "done" || status == "completed") ? UI::Theme::color(16, 185, 129)
                  : (status == "failed" || status == "error")   ? UI::Theme::color(239, 68, 68)
                                                                : UI::Theme::color(51, 65, 85);
    QString stText = (status == "running" || node.isGenerating())  ? "RUNNING"
                     : (status == "done" || status == "completed") ? "READY"
                     : (status == "failed" || status == "error")   ? "ERROR"
                                                                   : "IDLE";
    float stW = 54.0f;
    QRectF stRect(10 + contentW - stW - 4.0f, contentY + 3.0f, stW, barH - 6.0f);
    p.setPen(Qt::NoPen);
    p.setBrush(stBg);
    p.drawRoundedRect(stRect, 3.0, 3.0);
    p.setFont(makeNodeFont(6.5f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(stRect, Qt::AlignCenter, UI::I18n::text(stText));

    // Action Buttons at bottom
    float btnH = 28.0f;
    float btnY = nh - 12.0f - btnH;
    QRectF runBtn(10, btnY, (contentW - 8.0f) * 0.65f, btnH);
    p.setBrush(UI::Theme::color(16, 185, 129));
    p.drawRoundedRect(runBtn, 5.0, 5.0);
    p.setFont(makeNodeFont(8.5f, QFont::Bold));
    p.setPen(Qt::white);
    p.drawText(runBtn, Qt::AlignCenter, UI::I18n::text("⚡ Run Comfy"));

    QRectF cfgBtn(runBtn.right() + 8.0f, btnY, contentW - runBtn.width() - 8.0f, btnH);
    p.setBrush(UI::Theme::color(30, 41, 59));
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.drawRoundedRect(cfgBtn, 5.0, 5.0);
    p.setPen(UI::Theme::color(226, 232, 240));
    p.setFont(makeNodeFont(8.0f, QFont::DemiBold));
    p.drawText(cfgBtn, Qt::AlignCenter, UI::I18n::text("⚙️ Inspect"));

    // Central Preview / Information Area
    float previewY = contentY + barH + 6.0f;
    float previewH = std::max(50.0f, btnY - previewY - 6.0f);
    QRectF previewRect(10, previewY, contentW, previewH);
    p.setPen(QPen(UI::Theme::color(51, 65, 85), 1.0));
    p.setBrush(UI::Theme::color(15, 23, 42));
    p.drawRoundedRect(previewRect, 5.0, 5.0);

    std::string outImg = node.getOutputImagePath();
    if (!outImg.empty() && QFile::exists(QString::fromStdString(outImg))) {
        QImage preview = Services::PreviewImageCache::instance().getOriginal(QString::fromStdString(outImg));
        if (!preview.isNull()) {
            p.save();
            QPainterPath clip;
            clip.addRoundedRect(previewRect.adjusted(1, 1, -1, -1), 4.0, 4.0);
            p.setClipPath(clip);
            QImage scaled =
                preview.scaled(previewRect.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
            QRectF tr(previewRect.x() + (previewRect.width() - scaled.width()) * 0.5f,
                      previewRect.y() + (previewRect.height() - scaled.height()) * 0.5f, scaled.width(),
                      scaled.height());
            p.drawImage(tr, scaled);
            p.restore();
        }
    } else {
        p.setFont(makeNodeFont(8.5f));
        p.setPen(UI::Theme::color(100, 116, 139));
        p.drawText(previewRect, Qt::AlignCenter, UI::I18n::text("Double-click to open Comfy Inspector"));
    }
}

} // namespace Rendering::Nodes
