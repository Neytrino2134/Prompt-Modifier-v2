#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include "canvas/ImageInputLayout.h"
#include "rendering/ToggleAnimationManager.h"
#include <QPainterPath>
#include <QFile>
#include "services/PreviewImageCache.h"

namespace Rendering::Nodes {

void paintImageInput(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const Canvas::ImageInputLayout layout(node);

    int curMode = node.getImageInputMode();
    int rows = node.getGridRows();
    int cols = node.getGridCols();
    int totalAssets = (curMode == 3) ? (rows * cols + (node.isIncludeOriginal() ? 1 : 0)) : ((curMode == 4) ? (int)node.getBatchFiles().size() : 1);

    auto panel = [&](QRectF rect, const QColor& bg = QColor(18, 29, 43)) {
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawRoundedRect(rect, 8.0, 8.0);
    };

    auto button = [&](QRectF rect, const QString& text, int id, bool checked = false, bool enabled = true, const QColor& activeColor = QColor(0, 126, 174)) {
        const bool hover = (node.getHoveredEditorControl() == id) && enabled;
        p.setPen(Qt::NoPen);
        p.setBrush(checked ? activeColor : hover ? QColor(29, 77, 101) : QColor(24, 36, 52));
        p.drawRoundedRect(rect, 6.0, 6.0);
        p.setPen(enabled ? (checked ? QColor(255, 255, 255) : QColor(222, 238, 255)) : QColor(78, 94, 113));
        p.setFont(makeNodeFont(8.0f * layout.scale, QFont::DemiBold));
        p.drawText(rect.adjusted(2, 0, -2, 0), Qt::AlignCenter, text);
    };

    // ==========================================
    // 1. TOP MODE TABS (4 Large Prominent Cards)
    // ==========================================
    // 0: Single Image, 1: Multiple Frames, 2: Multiple Grid, 3: Batch
    int activeTabIndex = Canvas::ImageInputLayout::modeToTabIndex(curMode);
    struct TabDef {
        QString title;
        int iconType; // 0: single, 1: frames, 2: grid, 3: batch
    };
    std::vector<TabDef> tabDefs = {
        {"Single Image", 0},
        {"Multiple Frames", 1},
        {"Multiple Grid", 2},
        {"Batch", 3}
    };

    for (int i = 0; i < 4; ++i) {
        QRectF tRect = layout.modeTab(i);
        bool isActive = (i == activeTabIndex);
        bool isHover = (node.getHoveredEditorControl() == i);

        p.setPen(isActive ? QPen(QColor(14, 165, 233), 1.5) : QPen(QColor(30, 41, 59), 1.0));
        p.setBrush(isActive ? QColor(14, 116, 144, 80) : isHover ? QColor(24, 36, 52) : QColor(15, 23, 42));
        p.drawRoundedRect(tRect, 7.0, 7.0);

        // Tab Vector Icon
        QPointF c = tRect.center();
        float iconY = tRect.top() + 16.0f * layout.scale;
        p.save();
        p.setPen(QPen(isActive ? QColor(0, 210, 255) : isHover ? QColor(226, 232, 240) : QColor(148, 163, 184), 1.4));
        p.setBrush(Qt::NoBrush);

        if (tabDefs[i].iconType == 0) {
            // Single image
            p.drawRoundedRect(QRectF(c.x() - 9, iconY - 7, 18, 14), 2.0, 2.0);
            p.drawEllipse(QPointF(c.x() - 4, iconY - 2), 2, 2);
            QPainterPath mtn;
            mtn.moveTo(c.x() - 7, iconY + 5);
            mtn.lineTo(c.x() - 1, iconY);
            mtn.lineTo(c.x() + 4, iconY + 5);
            p.drawPath(mtn);
        } else if (tabDefs[i].iconType == 1) {
            // Multiple frames (overlapping squares)
            p.drawRoundedRect(QRectF(c.x() - 9, iconY - 7, 12, 10), 1.5, 1.5);
            p.drawRoundedRect(QRectF(c.x() - 3, iconY - 3, 12, 10), 1.5, 1.5);
        } else if (tabDefs[i].iconType == 2) {
            // Multiple grid (2x2 grid)
            QRectF gr(c.x() - 8, iconY - 7, 16, 14);
            p.drawRoundedRect(gr, 2.0, 2.0);
            p.drawLine(QPointF(gr.center().x(), gr.top()), QPointF(gr.center().x(), gr.bottom()));
            p.drawLine(QPointF(gr.left(), gr.center().y()), QPointF(gr.right(), gr.center().y()));
        } else {
            // Batch (folder icon)
            QPainterPath fld;
            fld.moveTo(c.x() - 8, iconY - 5);
            fld.lineTo(c.x() - 3, iconY - 5);
            fld.lineTo(c.x() - 1, iconY - 3);
            fld.lineTo(c.x() + 8, iconY - 3);
            fld.lineTo(c.x() + 8, iconY + 6);
            fld.lineTo(c.x() - 8, iconY + 6);
            fld.closeSubpath();
            p.drawPath(fld);
        }
        p.restore();

        // Label
        p.setFont(makeNodeFont(7.0f * layout.scale, isActive ? QFont::Bold : QFont::DemiBold));
        p.setPen(isActive ? QColor(255, 255, 255) : QColor(148, 163, 184));
        QRectF txtRect(tRect.left() + 2, tRect.bottom() - 20.0f * layout.scale, tRect.width() - 4, 16.0f * layout.scale);
        p.drawText(txtRect, Qt::AlignCenter, tabDefs[i].title);
    }

    // ==========================================
    // 2. DROP ZONE / IMAGE PREVIEW AREA
    // ==========================================
    QRectF dropZone = layout.dropZone();
    std::string imgPath = node.getImagePathA();
    bool hasImage = (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath)));

    if (!hasImage) {
        // Dashed border placeholder container matching mockup
        p.setPen(QPen(QColor(51, 65, 85), 1.5, Qt::DashLine));
        p.setBrush(QColor(15, 23, 42, 140));
        p.drawRoundedRect(dropZone, 8.0, 8.0);

        // Center Icon & Text
        QPointF dzCenter = dropZone.center();
        float phIconY = dzCenter.y() - 36.0f * layout.scale;

        // Image icon placeholder
        p.setPen(QPen(QColor(100, 116, 139), 1.8));
        p.setBrush(Qt::NoBrush);
        QRectF phBox(dzCenter.x() - 18, phIconY - 14, 36, 28);
        p.drawRoundedRect(phBox, 3.0, 3.0);
        p.drawEllipse(QPointF(phBox.left() + 10, phBox.top() + 8), 3, 3);
        QPainterPath phMtn;
        phMtn.moveTo(phBox.left() + 4, phBox.bottom() - 4);
        phMtn.lineTo(phBox.left() + 16, phBox.top() + 12);
        phMtn.lineTo(phBox.left() + 24, phBox.top() + 18);
        phMtn.lineTo(phBox.left() + 32, phBox.bottom() - 4);
        p.drawPath(phMtn);

        p.setFont(makeNodeFont(9.0f * layout.scale, QFont::DemiBold));
        p.setPen(QColor(226, 232, 240));
        p.drawText(QRectF(dropZone.left(), phIconY + 18.0f * layout.scale, dropZone.width(), 20.0f * layout.scale),
                   Qt::AlignCenter, "Drop image here");

        p.setFont(makeNodeFont(7.5f * layout.scale, QFont::Normal));
        p.setPen(QColor(148, 163, 184));
        p.drawText(QRectF(dropZone.left(), phIconY + 36.0f * layout.scale, dropZone.width(), 16.0f * layout.scale),
                   Qt::AlignCenter, "or click to browse");

        // Prominent Blue Browse Button
        QRectF browseBtn = layout.browseButton();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(2, 132, 199));
        p.drawRoundedRect(browseBtn, 6.0, 6.0);
        p.setFont(makeNodeFont(8.5f * layout.scale, QFont::Bold));
        p.setPen(QColor(255, 255, 255));
        p.drawText(browseBtn, Qt::AlignCenter, "📁  Browse Image");

        // Subtitle formats
        p.setFont(makeNodeFont(6.8f * layout.scale, QFont::Normal));
        p.setPen(QColor(100, 116, 139));
        p.drawText(QRectF(dropZone.left(), browseBtn.bottom() + 8.0f, dropZone.width(), 16.0f),
                   Qt::AlignCenter, "PNG, JPG, JPEG, WEBP, BMP, TIFF, PSD, EXR");
    } else {
        // Draw Actual Image & Crop/Frame/Grid overlays
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(11, 16, 26));
        p.drawRoundedRect(dropZone, 8.0, 8.0);

        QImage imgFile=Services::PreviewImageCache::instance().getOriginal(QString::fromStdString(imgPath));
        if (!imgFile.isNull()) {
            p.save();
            QPainterPath clip;
            clip.addRoundedRect(dropZone.adjusted(2, 2, -2, -2), 6.0, 6.0);
            p.setClipPath(clip);

            const QRectF tr = drawOriginalImagePreview(context, imgFile, QString::fromStdString(imgPath), dropZone);

            // Overlays based on active mode
            if (curMode == 2) {
                // Multiple Frames Overlay
                auto frameItems = node.getFrameItems();
                int selIdx = node.getSelectedFrameIndex();
                for (size_t i = 0; i < frameItems.size(); ++i) {
                    const auto& fi = frameItems[i];
                    QRectF fr = fi.rect;
                    float fx = tr.x() + fr.x() * tr.width();
                    float fy = tr.y() + fr.y() * tr.height();
                    float fw = fr.width() * tr.width();
                    float fh = fr.height() * tr.height();
                    QRectF fRect(fx, fy, fw, fh);
                    bool isSel = (static_cast<int>(i) == selIdx);

                    p.setPen(QPen(isSel ? QColor(0, 229, 255) : QColor(148, 163, 184, 200), isSel ? 2.0 : 1.2));
                    p.setBrush(Qt::NoBrush);
                    p.drawRect(fRect);

                    int fiCols = std::clamp(fi.cols, 1, 20);
                    int fiRows = std::clamp(fi.rows, 1, 20);
                    if (fiCols > 1 || fiRows > 1) {
                        p.setPen(QPen(isSel ? QColor(0, 229, 255, 160) : QColor(148, 163, 184, 120), 1.0, Qt::DashLine));
                        for (int c = 1; c < fiCols; ++c) {
                            float divX = fx + (float(c) / fiCols) * fw;
                            p.drawLine(QPointF(divX, fy), QPointF(divX, fy + fh));
                        }
                        for (int r = 1; r < fiRows; ++r) {
                            float divY = fy + (float(r) / fiRows) * fh;
                            p.drawLine(QPointF(fx, divY), QPointF(fx + fw, divY));
                        }
                    }

                    if (isSel) {
                        float cornerLen = 8.0f;
                        p.setPen(QPen(QColor(255, 255, 255), 2.2, Qt::SolidLine, Qt::SquareCap));
                        p.drawLine(QPointF(fx, fy), QPointF(fx + cornerLen, fy));
                        p.drawLine(QPointF(fx, fy), QPointF(fx, fy + cornerLen));
                        p.drawLine(QPointF(fx + fw, fy), QPointF(fx + fw - cornerLen, fy));
                        p.drawLine(QPointF(fx + fw, fy), QPointF(fx + fw, fy + cornerLen));
                        p.drawLine(QPointF(fx, fy + fh), QPointF(fx + cornerLen, fy + fh));
                        p.drawLine(QPointF(fx, fy + fh), QPointF(fx, fy + fh - cornerLen));
                        p.drawLine(QPointF(fx + fw, fy + fh), QPointF(fx + fw - cornerLen, fy + fh));
                        p.drawLine(QPointF(fx + fw, fy + fh), QPointF(fx + fw, fy + fh - cornerLen));
                    }

                    QString badgeTxt = (fiCols > 1 || fiRows > 1) ? QString("#%1 (%2×%3)").arg(i + 1).arg(fiCols).arg(fiRows) : QString("#%1").arg(i + 1);
                    p.setFont(makeNodeFont(6.8f, QFont::Bold));
                    QFontMetrics fmB(p.font());
                    int bW = fmB.horizontalAdvance(badgeTxt) + 8;
                    QRectF badge(fx + 3, fy + 3, bW, 14);
                    p.setPen(Qt::NoPen);
                    p.setBrush(isSel ? QColor(0, 229, 255) : QColor(30, 41, 59, 220));
                    p.drawRoundedRect(badge, 2.5, 2.5);
                    p.setPen(isSel ? QColor(15, 23, 42) : QColor(241, 245, 249));
                    p.drawText(badge, Qt::AlignCenter, badgeTxt);
                }
            } else if (curMode == 3 || curMode == 1) {
                // Multiple Grid or Single Crop Overlay
                float cx = tr.x() + node.getCropX() * tr.width();
                float cy = tr.y() + node.getCropY() * tr.height();
                float cw = node.getCropW() * tr.width();
                float ch = node.getCropH() * tr.height();
                QRectF overRect(cx, cy, cw, ch);

                p.setPen(QPen(QColor(0, 210, 255), 1.8));
                p.setBrush(Qt::NoBrush);
                p.drawRect(overRect);

                // 4 Corner brackets
                float cornerLen = 10.0f;
                p.setPen(QPen(QColor(255, 255, 255), 2.5, Qt::SolidLine, Qt::SquareCap));
                p.drawLine(QPointF(cx, cy), QPointF(cx + cornerLen, cy));
                p.drawLine(QPointF(cx, cy), QPointF(cx, cy + cornerLen));
                p.drawLine(QPointF(cx + cw, cy), QPointF(cx + cw - cornerLen, cy));
                p.drawLine(QPointF(cx + cw, cy), QPointF(cx + cw, cy + cornerLen));
                p.drawLine(QPointF(cx, cy + ch), QPointF(cx + cornerLen, cy + ch));
                p.drawLine(QPointF(cx, cy + ch), QPointF(cx, cy + ch - cornerLen));
                p.drawLine(QPointF(cx + cw, cy + ch), QPointF(cx + cw - cornerLen, cy + ch));
                p.drawLine(QPointF(cx + cw, cy + ch), QPointF(cx + cw, cy + ch - cornerLen));

                // 4 Edge handles
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(255, 255, 255));
                p.drawRoundedRect(QRectF(cx + cw * 0.5f - 6.0f, cy - 2.5f, 12.0f, 5.0f), 2.0, 2.0);
                p.drawRoundedRect(QRectF(cx + cw * 0.5f - 6.0f, cy + ch - 2.5f, 12.0f, 5.0f), 2.0, 2.0);
                p.drawRoundedRect(QRectF(cx - 2.5f, cy + ch * 0.5f - 6.0f, 5.0f, 12.0f), 2.0, 2.0);
                p.drawRoundedRect(QRectF(cx + cw - 2.5f, cy + ch * 0.5f - 6.0f, 5.0f, 12.0f), 2.0, 2.0);

                // Grid dividers and numbered cell badges if in Multiple Grid mode
                if (curMode == 3) {
                    const auto cells = node.computeGridSliceRects();
                    int cellIdx = 1;
                    const auto selCells = node.getSelectedGridCells();
                    bool hasCellFilter = !selCells.empty();

                    for (const auto& [cell, label] : cells) {
                        Q_UNUSED(label);
                        bool isCellSelected = !hasCellFilter || node.isGridCellSelected(cellIdx - 1);
                        const QRectF screenCell(tr.x() + cell.x() * tr.width(), tr.y() + cell.y() * tr.height(), cell.width() * tr.width(), cell.height() * tr.height());

                        if (isCellSelected) {
                            p.setBrush(Qt::NoBrush);
                            p.setPen(QPen(QColor(0, 210, 255, 220), 1.2));
                            p.drawRect(screenCell);

                            QRectF badge(screenCell.left() + 4, screenCell.top() + 4, 22, 14);
                            p.setPen(Qt::NoPen);
                            p.setBrush(QColor(0, 229, 255));
                            p.drawRoundedRect(badge, 2.5, 2.5);
                            p.setFont(makeNodeFont(6.8f, QFont::Bold));
                            p.setPen(QColor(15, 23, 42));
                            p.drawText(badge, Qt::AlignCenter, QString("#%1").arg(cellIdx));
                        } else {
                            p.setBrush(QColor(15, 23, 42, 130));
                            p.setPen(QPen(QColor(71, 85, 105, 140), 1.0, Qt::DotLine));
                            p.drawRect(screenCell);

                            QRectF badge(screenCell.left() + 4, screenCell.top() + 4, 22, 14);
                            p.setPen(Qt::NoPen);
                            p.setBrush(QColor(30, 41, 59, 180));
                            p.drawRoundedRect(badge, 2.5, 2.5);
                            p.setFont(makeNodeFont(6.8f, QFont::Normal));
                            p.setPen(QColor(148, 163, 184));
                            p.drawText(badge, Qt::AlignCenter, QString("#%1").arg(cellIdx));
                        }
                        cellIdx++;
                    }
                }
            }

            p.restore();

            // Resolution badge at bottom-left
            QString resText = QString("%1×%2 px").arg(imgFile.width()).arg(imgFile.height());
            p.setFont(makeNodeFont(7.2f, QFont::Bold));
            QFontMetrics fm(p.font());
            int badgeW = fm.horizontalAdvance(resText) + 12;
            int badgeH = 18;
            QRectF resBadge(dropZone.x() + 8, dropZone.bottom() - badgeH - 8, badgeW, badgeH);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(15, 23, 42, 220));
            p.drawRoundedRect(resBadge, 4.0, 4.0);
            p.setPen(QColor(226, 232, 240));
            p.drawText(resBadge, Qt::AlignCenter, resText);

            // Floating action buttons at top right if hovered
            if (node.isImageAreaHovered()) {
                drawImageActionBar(p, dropZone, node.getHoveredImageActionBtn());
            }
        }
    }

    // ==========================================
    // 3. SETTINGS SECTION (FLAT CARD CONTAINER)
    // ==========================================
    QRectF setPanel = layout.settingsPanel();
    panel(setPanel, QColor(18, 29, 43));

    if (curMode == 3) {
        // --- Multiple Grid Settings ---
        // Header
        p.setFont(makeNodeFont(8.5f * layout.scale, QFont::Bold));
        p.setPen(QColor(222, 238, 255));
        p.drawText(QRectF(setPanel.left() + 12, setPanel.top() + 6, 160, 20), Qt::AlignVCenter | Qt::AlignLeft, "⊞  Grid Settings");

        p.setFont(makeNodeFont(7.0f * layout.scale, QFont::Normal));
        p.setPen(QColor(148, 163, 184));
        p.drawText(QRectF(setPanel.left() + 130, setPanel.top() + 6, 180, 20), Qt::AlignVCenter | Qt::AlignLeft, "Split image into rows & columns");

        // Sub-mode pill toggle: [Grid] [Custom]
        QRectF gToggle = layout.gridModeToggle();
        p.setPen(QPen(QColor(43, 58, 80), 1.0));
        p.setBrush(QColor(15, 23, 42));
        p.drawRoundedRect(gToggle, 4.0, 4.0);

        bool isCustomDivs = node.isCustomDividersEnabled();
        QRectF gPillLeft(gToggle.left(), gToggle.top(), gToggle.width() * 0.5f, gToggle.height());
        QRectF gPillRight(gToggle.center().x(), gToggle.top(), gToggle.width() * 0.5f, gToggle.height());

        p.setPen(Qt::NoPen);
        p.setBrush(!isCustomDivs ? QColor(2, 132, 199) : Qt::transparent);
        p.drawRoundedRect(gPillLeft, 3.5, 3.5);
        p.setBrush(isCustomDivs ? QColor(2, 132, 199) : Qt::transparent);
        p.drawRoundedRect(gPillRight, 3.5, 3.5);

        p.setFont(makeNodeFont(7.0f * layout.scale, QFont::DemiBold));
        p.setPen(!isCustomDivs ? QColor(255, 255, 255) : QColor(148, 163, 184));
        p.drawText(gPillLeft, Qt::AlignCenter, "Grid");
        p.setPen(isCustomDivs ? QColor(255, 255, 255) : QColor(148, 163, 184));
        p.drawText(gPillRight, Qt::AlignCenter, "Custom");

        // Left Stepper: Rows (Y)
        QRectF leftCol = layout.gridLeftCol();
        p.setFont(makeNodeFont(7.8f * layout.scale, QFont::DemiBold));
        p.setPen(QColor(222, 238, 255));
        p.drawText(QRectF(leftCol.left(), leftCol.top() + 2, 80, 22), Qt::AlignVCenter | Qt::AlignLeft, "Rows (Y)");

        button(layout.rowsMinusBtn(), "-", Canvas::ImageInputLayout::RowsMinus);
        // Value box
        QRectF rVal = layout.rowsValueRect();
        p.setPen(QPen(QColor(43, 58, 80), 1.0));
        p.setBrush(QColor(15, 23, 42));
        p.drawRoundedRect(rVal, 4.0, 4.0);
        p.setFont(makeNodeFont(8.0f * layout.scale, QFont::Bold));
        p.setPen(QColor(255, 255, 255));
        p.drawText(rVal, Qt::AlignCenter, QString::number(rows));
        button(layout.rowsPlusBtn(), "+", Canvas::ImageInputLayout::RowsPlus);

        // Right Stepper: Columns (X)
        QRectF rightCol = layout.gridRightCol();
        p.setFont(makeNodeFont(7.8f * layout.scale, QFont::DemiBold));
        p.setPen(QColor(222, 238, 255));
        p.drawText(QRectF(rightCol.left(), rightCol.top() + 2, 80, 22), Qt::AlignVCenter | Qt::AlignLeft, "Columns (X)");

        button(layout.colsMinusBtn(), "-", Canvas::ImageInputLayout::ColsMinus);
        // Value box
        QRectF cVal = layout.colsValueRect();
        p.setPen(QPen(QColor(43, 58, 80), 1.0));
        p.setBrush(QColor(15, 23, 42));
        p.drawRoundedRect(cVal, 4.0, 4.0);
        p.setFont(makeNodeFont(8.0f * layout.scale, QFont::Bold));
        p.setPen(QColor(255, 255, 255));
        p.drawText(cVal, Qt::AlignCenter, QString::number(cols));
        button(layout.colsPlusBtn(), "+", Canvas::ImageInputLayout::ColsPlus);

        // Quick Presets Row
        struct Preset { int r; int c; QString lbl; };
        std::vector<Preset> leftPresets = {{1, 1, "1×1"}, {1, 2, "1×2"}, {2, 1, "2×1"}, {2, 2, "2×2"}, {3, 3, "3×3"}, {4, 4, "4×4"}};
        for (int i = 0; i < 6; ++i) {
            bool isCur = (rows == leftPresets[i].r && cols == leftPresets[i].c);
            button(layout.rowPresetBtn(i), leftPresets[i].lbl, Canvas::ImageInputLayout::PresetBase + i, isCur);
        }

        std::vector<Preset> rightPresets = {{2, 3, "2×3"}, {3, 4, "3×4"}, {4, 3, "4×3"}, {4, 5, "4×5"}, {5, 5, "5×5"}, {0, 0, "Reset"}};
        for (int i = 0; i < 6; ++i) {
            bool isCur = (rows == rightPresets[i].r && cols == rightPresets[i].c && rightPresets[i].r != 0);
            button(layout.colPresetBtn(i), rightPresets[i].lbl, Canvas::ImageInputLayout::PresetBase + 6 + i, isCur);
        }
    } else if (curMode == 2) {
        // --- Multiple Frames Settings ---
        p.setFont(makeNodeFont(8.5f * layout.scale, QFont::Bold));
        p.setPen(QColor(222, 238, 255));
        p.drawText(QRectF(setPanel.left() + 12, setPanel.top() + 6, 160, 20), Qt::AlignVCenter | Qt::AlignLeft, "⬚  Frames Management");

        // Action Buttons Row: [+ Frame], [Duplicate], [Delete], [Reset]
        float bY = setPanel.top() + 32.0f;
        float bW = (setPanel.width() - 24.0f - 18.0f) / 4.0f;
        QRectF bAdd(setPanel.left() + 12, bY, bW, 28.0f * layout.scale);
        QRectF bDup(setPanel.left() + 12 + (bW + 6), bY, bW, 28.0f * layout.scale);
        QRectF bDel(setPanel.left() + 12 + (bW + 6) * 2, bY, bW, 28.0f * layout.scale);
        QRectF bClr(setPanel.left() + 12 + (bW + 6) * 3, bY, bW, 28.0f * layout.scale);

        button(bAdd, "+ Add Frame", 200, false, true, QColor(2, 132, 199));
        button(bDup, "Duplicate", 201);
        button(bDel, "Delete", 202);
        button(bClr, "Reset All", 203);
    } else if (curMode == 4) {
        // --- Batch Settings ---
        p.setFont(makeNodeFont(8.5f * layout.scale, QFont::Bold));
        p.setPen(QColor(222, 238, 255));
        p.drawText(QRectF(setPanel.left() + 12, setPanel.top() + 6, 160, 20), Qt::AlignVCenter | Qt::AlignLeft, "📦  Batch Directory");

        int bCount = static_cast<int>(node.getBatchFiles().size());
        int bIdx = node.getSelectedBatchIndex() + 1;

        QRectF navBox(setPanel.left() + 12, setPanel.top() + 32.0f, 130, 28.0f * layout.scale);
        p.setPen(QPen(QColor(43, 58, 80), 1.0));
        p.setBrush(QColor(15, 23, 42));
        p.drawRoundedRect(navBox, 4.0, 4.0);

        QRectF bL(navBox.left(), navBox.top(), 26, navBox.height());
        QRectF bM(navBox.left() + 26, navBox.top(), navBox.width() - 52, navBox.height());
        QRectF bR(navBox.right() - 26, navBox.top(), 26, navBox.height());

        p.setFont(makeNodeFont(7.5f, QFont::Bold));
        p.setPen(QColor(56, 189, 248));
        p.drawText(bL, Qt::AlignCenter, "◀");
        p.drawText(bR, Qt::AlignCenter, "▶");
        p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
        p.setPen(QColor(226, 232, 240));
        p.drawText(bM, Qt::AlignCenter, bCount > 0 ? QString("%1 / %2").arg(bIdx).arg(bCount) : "Empty");

        // Action button to apply to all
        QRectF bAppAll(setPanel.right() - 170.0f, setPanel.top() + 32.0f, 158.0f, 28.0f * layout.scale);
        button(bAppAll, "Apply Grid to All", 300);
    } else {
        // --- Single Crop Presets ---
        p.setFont(makeNodeFont(8.0f * layout.scale, QFont::DemiBold));
        p.setPen(QColor(222, 238, 255));
        p.drawText(QRectF(setPanel.left() + 12, setPanel.top() + 4, 100, 20), Qt::AlignVCenter | Qt::AlignLeft, "Aspect Presets");

        struct CropPreset { QString label; float w; };
        std::vector<CropPreset> cPresets = {
            {"1:1", 42.0f}, {"16:9", 48.0f}, {"9:16", 48.0f}, {"4:3", 42.0f}, {"3:4", 42.0f}, {"Free", 48.0f}, {"Reset", 52.0f}
        };
        float cpx = setPanel.left() + 110.0f;
        for (size_t i = 0; i < cPresets.size(); ++i) {
            QRectF cpRect(cpx, setPanel.top() + 6.0f, cPresets[i].w, 26.0f * layout.scale);
            button(cpRect, cPresets[i].label, 400 + static_cast<int>(i));
            cpx += cPresets[i].w + 6.0f;
        }
    }

    // ==========================================
    // 4. OPTIONS SECTION (2 LARGE SLIDING TOGGLES)
    // ==========================================
    auto drawToggleCard = [&](QRectF rect, const QString& title, const QString& subtitle, int toggleId, bool isOn) {
        panel(rect);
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
        p.drawText(QRectF(rect.x() + 12, rect.y() + 26.0f * layout.scale, rect.width() - 20, 20.0f * layout.scale),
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
        p.drawEllipse(QRectF(thumbX, track.y() + 3.0f * layout.scale, 18.0f * layout.scale, 18.0f * layout.scale));
    };

    drawToggleCard(layout.toggleIncludeOriginal(),
                   "Include original image",
                   "Keep source image with assets",
                   Canvas::ImageInputLayout::ToggleIncludeOrig,
                   node.isIncludeOriginal());

    drawToggleCard(layout.toggleBorderThickness(),
                   "Border thickness",
                   "Add spacing between tiles",
                   Canvas::ImageInputLayout::ToggleBorderThick,
                   node.isBorderThicknessEnabled());

    // ==========================================
    // 5. ASSET SET ROW (NAME FIELD & PACK INFO)
    // ==========================================
    QRectF asPanel = layout.assetSetPanel();
    panel(asPanel, QColor(15, 23, 42));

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
    p.drawText(nameBox.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, nameText.isEmpty() ? "Asset_Name" : nameText);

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
