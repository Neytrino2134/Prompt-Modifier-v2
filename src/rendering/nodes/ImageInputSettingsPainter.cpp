#include "ImageInputPaintSupport.h"
namespace Rendering::Nodes {
void paintImageInputSettings(const ImageInputPaintContext &state) {
    auto &p = state.p;
    const auto &node = state.node;
    const auto &layout = state.layout;
    const int curMode = state.curMode;
    const int rows = state.rows;
    const int cols = state.cols;
    // ==========================================
    // 3. SETTINGS SECTION (FLAT CARD CONTAINER)
    // ==========================================
    QRectF setPanel = layout.settingsPanel();
    state.panel(setPanel, QColor(18, 29, 43));

    if (curMode == 3) {
        // --- Multiple Grid Settings ---
        // Header
        p.setFont(makeNodeFont(8.5f * layout.scale, QFont::Bold));
        p.setPen(QColor(222, 238, 255));
        p.drawText(QRectF(setPanel.left() + 12, setPanel.top() + 6, 160, 20),
                   Qt::AlignVCenter | Qt::AlignLeft, "⊞  Grid Settings");

        p.setFont(makeNodeFont(7.0f * layout.scale, QFont::Normal));
        p.setPen(QColor(148, 163, 184));
        p.drawText(QRectF(setPanel.left() + 130, setPanel.top() + 6, 180, 20),
                   Qt::AlignVCenter | Qt::AlignLeft, "Split image into rows & columns");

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
        p.drawText(QRectF(leftCol.left(), leftCol.top() + 2, 80, 22), Qt::AlignVCenter | Qt::AlignLeft,
                   "Rows (Y)");

        state.button(layout.rowsMinusBtn(), "-", Canvas::ImageInputLayout::RowsMinus);
        // Value box
        QRectF rVal = layout.rowsValueRect();
        p.setPen(QPen(QColor(43, 58, 80), 1.0));
        p.setBrush(QColor(15, 23, 42));
        p.drawRoundedRect(rVal, 4.0, 4.0);
        p.setFont(makeNodeFont(8.0f * layout.scale, QFont::Bold));
        p.setPen(QColor(255, 255, 255));
        p.drawText(rVal, Qt::AlignCenter, QString::number(rows));
        state.button(layout.rowsPlusBtn(), "+", Canvas::ImageInputLayout::RowsPlus);

        // Right Stepper: Columns (X)
        QRectF rightCol = layout.gridRightCol();
        p.setFont(makeNodeFont(7.8f * layout.scale, QFont::DemiBold));
        p.setPen(QColor(222, 238, 255));
        p.drawText(QRectF(rightCol.left(), rightCol.top() + 2, 80, 22), Qt::AlignVCenter | Qt::AlignLeft,
                   "Columns (X)");

        state.button(layout.colsMinusBtn(), "-", Canvas::ImageInputLayout::ColsMinus);
        // Value box
        QRectF cVal = layout.colsValueRect();
        p.setPen(QPen(QColor(43, 58, 80), 1.0));
        p.setBrush(QColor(15, 23, 42));
        p.drawRoundedRect(cVal, 4.0, 4.0);
        p.setFont(makeNodeFont(8.0f * layout.scale, QFont::Bold));
        p.setPen(QColor(255, 255, 255));
        p.drawText(cVal, Qt::AlignCenter, QString::number(cols));
        state.button(layout.colsPlusBtn(), "+", Canvas::ImageInputLayout::ColsPlus);

        // Quick Presets Row
        struct Preset {
            int r;
            int c;
            QString lbl;
        };
        std::vector<Preset> leftPresets = {{1, 1, "1×1"}, {1, 2, "1×2"}, {2, 1, "2×1"},
                                           {2, 2, "2×2"}, {3, 3, "3×3"}, {4, 4, "4×4"}};
        for (int i = 0; i < 6; ++i) {
            bool isCur = (rows == leftPresets[i].r && cols == leftPresets[i].c);
            state.button(layout.rowPresetBtn(i), leftPresets[i].lbl, Canvas::ImageInputLayout::PresetBase + i,
                         isCur);
        }

        std::vector<Preset> rightPresets = {{2, 3, "2×3"}, {3, 4, "3×4"}, {4, 3, "4×3"},
                                            {4, 5, "4×5"}, {5, 5, "5×5"}, {0, 0, "Reset"}};
        for (int i = 0; i < 6; ++i) {
            bool isCur = (rows == rightPresets[i].r && cols == rightPresets[i].c && rightPresets[i].r != 0);
            state.button(layout.colPresetBtn(i), rightPresets[i].lbl,
                         Canvas::ImageInputLayout::PresetBase + 6 + i, isCur);
        }
    } else if (curMode == 2) {
        // --- Multiple Frames Settings ---
        p.setFont(makeNodeFont(8.5f * layout.scale, QFont::Bold));
        p.setPen(QColor(222, 238, 255));
        p.drawText(QRectF(setPanel.left() + 12, setPanel.top() + 6, 160, 20),
                   Qt::AlignVCenter | Qt::AlignLeft, "⬚  Frames Management");

        // Action Buttons Row: [+ Frame], [Duplicate], [Delete], [Reset]
        float bY = setPanel.top() + 32.0f;
        float bW = (setPanel.width() - 24.0f - 18.0f) / 4.0f;
        QRectF bAdd(setPanel.left() + 12, bY, bW, 28.0f * layout.scale);
        QRectF bDup(setPanel.left() + 12 + (bW + 6), bY, bW, 28.0f * layout.scale);
        QRectF bDel(setPanel.left() + 12 + (bW + 6) * 2, bY, bW, 28.0f * layout.scale);
        QRectF bClr(setPanel.left() + 12 + (bW + 6) * 3, bY, bW, 28.0f * layout.scale);

        state.button(bAdd, "+ Add Frame", 200, false, true, QColor(2, 132, 199));
        state.button(bDup, "Duplicate", 201);
        state.button(bDel, "Delete", 202);
        state.button(bClr, "Reset All", 203);
    } else if (curMode == 4) {
        // --- Batch Settings ---
        p.setFont(makeNodeFont(8.5f * layout.scale, QFont::Bold));
        p.setPen(QColor(222, 238, 255));
        p.drawText(QRectF(setPanel.left() + 12, setPanel.top() + 6, 160, 20),
                   Qt::AlignVCenter | Qt::AlignLeft, "📦  Batch Directory");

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
        state.button(bAppAll, "Apply Grid to All", 300);
    } else {
        // --- Single Crop Presets ---
        p.setFont(makeNodeFont(8.0f * layout.scale, QFont::DemiBold));
        p.setPen(QColor(222, 238, 255));
        p.drawText(QRectF(setPanel.left() + 12, setPanel.top() + 4, 100, 20),
                   Qt::AlignVCenter | Qt::AlignLeft, "Aspect Presets");

        struct CropPreset {
            QString label;
            float w;
        };
        std::vector<CropPreset> cPresets = {{"1:1", 42.0f}, {"16:9", 48.0f}, {"9:16", 48.0f}, {"4:3", 42.0f},
                                            {"3:4", 42.0f}, {"Free", 48.0f}, {"Reset", 52.0f}};
        float cpx = setPanel.left() + 110.0f;
        for (size_t i = 0; i < cPresets.size(); ++i) {
            QRectF cpRect(cpx, setPanel.top() + 6.0f, cPresets[i].w, 26.0f * layout.scale);
            state.button(cpRect, cPresets[i].label, 400 + static_cast<int>(i));
            cpx += cPresets[i].w + 6.0f;
        }
    }
}
} // namespace Rendering::Nodes
