#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "ImageInputPaintSupport.h"
namespace Rendering::Nodes {
void paintImageInputSettings(const ImageInputPaintContext &s) {
    auto &p = s.p;
    const auto &n = s.node;
    const auto &l = s.layout;
    if (l.fullscreen) { // floating panel with a draggable title
        p.setPen(QPen(UI::Theme::color(51, 65, 85, 230), 1.2));
        p.setBrush(UI::Theme::color(11, 19, 30, 246));
        p.drawRoundedRect(l.fsPanel, 12, 12);
        const bool hot = n.getHoveredEditorControl() == Canvas::ImageInputLayout::FullscreenPanelDrag;
        p.setPen(Qt::NoPen);
        p.setBrush(hot ? UI::Theme::color(29, 77, 101) : UI::Theme::color(20, 33, 49));
        p.drawRoundedRect(l.fsPanelHeader.adjusted(1, 1, -1, 0), 11, 11);
        p.setPen(QPen(UI::Theme::color(99, 139, 162), 1.5));
        const auto c = l.fsPanelHeader.center();
        for (int dy : {-3, 0, 3})
            p.drawLine(QPointF(c.x() - 13, c.y() + dy), QPointF(c.x() + 13, c.y() + dy));
        p.setPen(UI::Theme::color(176, 198, 224));
        p.setFont(makeNodeFont(8.f, QFont::DemiBold));
        p.drawText(l.fsPanelHeader.adjusted(14, 0, -14, 0), Qt::AlignVCenter | Qt::AlignLeft, UI::I18n::text("Settings"));
    }
    if (s.curMode == 0)
        return;
    s.panel(l.settingsPanel());
    if (s.curMode == 4) {
        s.button(l.batchSubMode(0), "Crop template", Canvas::ImageInputLayout::BatchCrop,
                 n.getBatchSubMode() == 0);
        s.button(l.batchSubMode(1), "Grid template", Canvas::ImageInputLayout::BatchGrid,
                 n.getBatchSubMode() != 0);
    }
    if (l.effectiveMode == 1) {
        const QStringList names{"1:1", "16:9", "9:16", "4:3", "3:4", "Full image"};
        const int ratios[6][2] = {{1, 1}, {16, 9}, {9, 16}, {4, 3}, {3, 4}, {0, 0}};
        for (int i = 0; i < 6; ++i)
            s.glyphButton(l.aspectBtn(i), names[i], Canvas::ImageInputLayout::AspectBase + i, false, i == 5 ? 5 : 4,
                          ratios[i][0], ratios[i][1]);
    } else if (l.effectiveMode == 3) {
        s.button(l.rowsMinusBtn(), "Y -", Canvas::ImageInputLayout::RowsMinus);
        s.button(l.rowsPlusBtn(), "+", Canvas::ImageInputLayout::RowsPlus);
        s.button(l.colsMinusBtn(), "X -", Canvas::ImageInputLayout::ColsMinus);
        s.button(l.colsPlusBtn(), "+", Canvas::ImageInputLayout::ColsPlus);
        p.setPen(UI::Theme::color(223, 239, 249));
        p.setFont(makeNodeFont(9, QFont::Bold));
        p.drawText(l.rowsValueRect(), Qt::AlignCenter, UI::I18n::text(QString::number(n.getGridRows())));
        p.drawText(l.colsValueRect(), Qt::AlignCenter, UI::I18n::text(QString::number(n.getGridCols())));
        for (int i = 0; i < 3; ++i) {
            auto [rows, cols] = Canvas::ImageInputLayout::quickGrids[i];
            if (rows)
                s.glyphButton(l.rowPresetBtn(i), QString("%1x%2").arg(rows).arg(cols),
                              Canvas::ImageInputLayout::PresetBase + i,
                              rows == n.getGridRows() && cols == n.getGridCols(), 3, rows, cols);
            else
                s.button(l.rowPresetBtn(i), "Reset", Canvas::ImageInputLayout::PresetBase + i,
                         rows == n.getGridRows() && cols == n.getGridCols());
        }
        s.button(l.gridPresetsMenu(),QString::fromUtf8("Другие шаблоны…"),Canvas::ImageInputLayout::GridPresetsMenu);
        s.button(l.toggleBorderThickness(), "Gutter", Canvas::ImageInputLayout::ToggleBorderThick,
                 n.isBorderThicknessEnabled());
        s.button(l.allEdgesButton(), "All edges", Canvas::ImageInputLayout::BorderMode,
                 n.getImageInputSetting("grid_border_mode", "inner") == "all" && l.gutter, l.gutter);
        s.button(l.borderControl(0), "-", Canvas::ImageInputLayout::BorderMinus);
        s.button(l.borderControl(2), "+", Canvas::ImageInputLayout::BorderPlus);
        p.setPen(UI::Theme::color(223, 239, 249));
        p.setFont(makeNodeFont(8, QFont::DemiBold));
        p.drawText(l.borderControl(1), Qt::AlignCenter, UI::I18n::text(QString::fromStdString(n.getImageInputSetting("grid_border_width", "2"))+" px"));
    } else if (l.effectiveMode == 2) {
        const bool polygonTool = n.getFrameTool() == "polygon";
        s.glyphButton(l.frameToolButton(0), {}, Canvas::ImageInputLayout::FrameToolRect, !polygonTool, 1);
        s.glyphButton(l.frameToolButton(1), {}, Canvas::ImageInputLayout::FrameToolPolygon, polygonTool, 2);
        const QStringList actions{"+ Frame", "Duplicate", "Delete", "Clear"};
        for (int i = 0; i < 4; ++i)
            s.button(l.frameAction(i), actions[i], Canvas::ImageInputLayout::FrameAdd + i);
        const auto frames = n.getFrameItems();
        int index = n.getSelectedFrameIndex();
        const auto selected =
            index >= 0 && index < int(frames.size()) ? frames[index] : Canvas::NodeEntity::FrameItem{};
        p.setPen(UI::Theme::color(145, 176, 194));
        p.setFont(makeNodeFont(7, QFont::DemiBold));
        p.drawText(l.cell(0, 6, l.controlsY() + 36 * l.scale), Qt::AlignCenter, UI::I18n::text(QString("#%1").arg(index + 1)));
        if (l.polygonSelected) {
            p.setPen(UI::Theme::color(145, 176, 194));
            p.setFont(makeNodeFont(7.5f, QFont::DemiBold));
            p.drawText(QRectF(l.cell(1, 6, l.controlsY() + 36 * l.scale).left(), l.controlsY() + 36 * l.scale,
                              l.contentW - 24, 28 * l.scale),
                       Qt::AlignVCenter | Qt::AlignLeft,
                       UI::I18n::text("N-gon: click an edge to add a point, drag points to reshape. No grid split."));
            return;
        }
        for (int i = 0; i < 5; ++i) {
            auto [rows, cols] = Canvas::ImageInputLayout::grids[i + 1];
            s.glyphButton(l.framePreset(i), QString("%1x%2").arg(rows).arg(cols),
                          Canvas::ImageInputLayout::FramePresetBase + i, false, 3, rows, cols);
        }
        const QStringList steppers{"X -", "+", "Y -", "+"};
        for (int i = 0; i < 4; ++i)
            s.button(l.frameGridControl(i * 2), steppers[i], Canvas::ImageInputLayout::FrameColsMinus + i);
        p.setPen(UI::Theme::color(223, 239, 249));
        p.drawText(l.frameGridControl(1), Qt::AlignCenter, UI::I18n::text(QString::number(selected.cols)));
        p.drawText(l.frameGridControl(5), Qt::AlignCenter, UI::I18n::text(QString::number(selected.rows)));
    }
}
} // namespace Rendering::Nodes
