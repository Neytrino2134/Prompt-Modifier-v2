#include "NodePainters.h"
#include "NodePaintPrimitives.h"
#include <QPainterPath>
#include <QFile>

namespace Rendering::Nodes {

void paintImageInput(const NodePaintContext& context) {
    auto& p = context.painter;
    const auto& node = context.node;
    const float nh = context.height;
    const float contentY = context.contentY;
    const float contentW = context.contentWidth;

    int curMode = node.getImageInputMode();
    int rows = node.getGridRows();
    int cols = node.getGridCols();
    int totalAssets = (curMode == 3) ? (rows * cols + (node.isIncludeOriginal() ? 1 : 0)) : ((curMode == 4) ? (int)node.getBatchFiles().size() : 1);

    // 1. Top Mode Tabs
    float tabsY = contentY;
    float tabsH = 26.0f;
    struct ModeTab { int id; QString label; float width; };
    std::vector<ModeTab> modeTabs = {
        { 0, "Обычный", 62.0f },
        { 1, "✂️ Single Crop", 90.0f },
        { 2, "⬚ Multiple Frames", 108.0f },
        { 3, "■ Multiple Grid", 94.0f },
        { 4, "📦 Batch", 64.0f }
    };

    float tabCurX = 10.0f;
    for (const auto& tab : modeTabs) {
        QRectF tabRect(tabCurX, tabsY, tab.width, tabsH);
        bool isActive = (curMode == tab.id);
        if (isActive) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(14, 165, 233));
            p.drawRoundedRect(tabRect, 4.0, 4.0);
            p.setPen(QColor(255, 255, 255));
            p.setFont(makeNodeFont(7.5f, QFont::Bold));
        } else {
            p.setPen(QPen(QColor(43, 58, 80), 1.0));
            p.setBrush(QColor(19, 27, 41));
            p.drawRoundedRect(tabRect, 4.0, 4.0);
            p.setPen(QColor(148, 163, 184));
            p.setFont(makeNodeFont(7.5f, QFont::Normal));
        }
        p.drawText(tabRect, Qt::AlignCenter, tab.label);
        tabCurX += tab.width + 4.0f;
    }

    // Right assets pack badge
    QString packBadge = QString("%1 assets pack").arg(totalAssets);
    p.setFont(makeNodeFont(7.0f, QFont::DemiBold));
    p.setPen(QColor(148, 163, 184));
    p.drawText(QRectF(10, tabsY, contentW, tabsH), Qt::AlignRight | Qt::AlignVCenter, packBadge);

    // 2. Mode Control Toolstrip
    float ctrlY = tabsY + tabsH + 6.0f;
    float ctrlH = 0.0f;

    if (curMode == 3) {
        // Multiple Grid Controls
        ctrlH = 78.0f;
        QRectF ctrlBox(10, ctrlY, contentW, ctrlH);
        p.setPen(QPen(QColor(30, 41, 59), 1.0));
        p.setBrush(QColor(15, 23, 42, 180));
        p.drawRoundedRect(ctrlBox, 5.0, 5.0);

        // Row 1: Steppers
        float row1Y = ctrlY + 5.0f;
        p.setFont(makeNodeFont(7.5f, QFont::Bold));
        p.setPen(QColor(0, 210, 255));
        p.drawText(QRectF(16, row1Y, 70, 20), Qt::AlignVCenter | Qt::AlignLeft, "Строки (Y):");

        // Rows [-] N [+]
        QRectF rMinus(88, row1Y + 1, 18, 18);
        QRectF rVal(108, row1Y + 1, 20, 18);
        QRectF rPlus(130, row1Y + 1, 18, 18);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(30, 41, 59));
        p.drawRoundedRect(rMinus, 3.0, 3.0);
        p.drawRoundedRect(rVal, 3.0, 3.0);
        p.drawRoundedRect(rPlus, 3.0, 3.0);
        p.setPen(QColor(241, 245, 249));
        p.drawText(rMinus, Qt::AlignCenter, "-");
        p.drawText(rVal, Qt::AlignCenter, QString::number(rows));
        p.drawText(rPlus, Qt::AlignCenter, "+");

        p.setPen(QColor(0, 210, 255));
        p.drawText(QRectF(160, row1Y, 75, 20), Qt::AlignVCenter | Qt::AlignLeft, "Столбцы (X):");

        // Cols [-] N [+]
        QRectF cMinus(238, row1Y + 1, 18, 18);
        QRectF cVal(258, row1Y + 1, 20, 18);
        QRectF cPlus(280, row1Y + 1, 18, 18);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(30, 41, 59));
        p.drawRoundedRect(cMinus, 3.0, 3.0);
        p.drawRoundedRect(cVal, 3.0, 3.0);
        p.drawRoundedRect(cPlus, 3.0, 3.0);
        p.setPen(QColor(241, 245, 249));
        p.drawText(cMinus, Qt::AlignCenter, "-");
        p.drawText(cVal, Qt::AlignCenter, QString::number(cols));
        p.drawText(cPlus, Qt::AlignCenter, "+");

        // Row 2: Grid Presets
        float row2Y = ctrlY + 28.0f;
        struct PresetItem { int r; int c; QString label; float w; };
        std::vector<PresetItem> presets = {
            {1, 2, "1×2", 28.0f}, {1, 3, "1×3", 28.0f}, {2, 1, "2×1", 28.0f}, {2, 2, "2×2", 28.0f},
            {3, 3, "3×3", 28.0f}, {3, 4, "3×4", 28.0f}, {4, 3, "4×3", 28.0f}, {4, 4, "4×4", 28.0f},
            {4, 5, "4×5", 28.0f}, {5, 4, "5×4", 28.0f}, {5, 5, "5×5", 28.0f}, {0, 0, "Сброс границ", 76.0f}
        };
        float px = 16.0f;
        for (const auto& pr : presets) {
            QRectF pRect(px, row2Y, pr.w, 18);
            bool isCur = (pr.r == rows && pr.c == cols);
            if (pr.r == 0) isCur = false; // Reset button
            if (isCur) {
                p.setPen(QPen(QColor(0, 210, 255), 1.2));
                p.setBrush(QColor(14, 116, 144));
                p.drawRoundedRect(pRect, 3.0, 3.0);
                p.setPen(QColor(255, 255, 255));
                p.setFont(makeNodeFont(6.8f, QFont::Bold));
            } else {
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(23, 33, 49));
                p.drawRoundedRect(pRect, 3.0, 3.0);
                p.setPen(QColor(148, 163, 184));
                p.setFont(makeNodeFont(6.8f, QFont::Normal));
            }
            p.drawText(pRect, Qt::AlignCenter, pr.label);
            px += pr.w + 3.0f;
        }

        // Row 3: Checkboxes
        float row3Y = ctrlY + 52.0f;
        // Checkbox 1: Border thickness
        bool bThick = node.isBorderThicknessEnabled();
        QRectF cb1(16, row3Y + 3, 12, 12);
        p.setPen(QPen(QColor(71, 85, 105), 1.0));
        p.setBrush(bThick ? QColor(14, 165, 233) : QColor(30, 41, 59));
        p.drawRoundedRect(cb1, 2.0, 2.0);
        if (bThick) {
            p.setPen(QPen(QColor(255, 255, 255), 1.5));
            p.drawLine(QPointF(18, row3Y + 9), QPointF(21, row3Y + 12));
            p.drawLine(QPointF(21, row3Y + 12), QPointF(26, row3Y + 6));
        }
        p.setFont(makeNodeFont(7.2f, QFont::Normal));
        p.setPen(QColor(226, 232, 240));
        p.drawText(QRectF(32, row3Y, 110, 18), Qt::AlignVCenter | Qt::AlignLeft, "Толщина границы");

        // Checkbox 2: Editable dividers
        bool cDivs = node.isCustomDividersEnabled();
        QRectF cb2(150, row3Y + 3, 12, 12);
        p.setPen(QPen(QColor(71, 85, 105), 1.0));
        p.setBrush(cDivs ? QColor(14, 165, 233) : QColor(30, 41, 59));
        p.drawRoundedRect(cb2, 2.0, 2.0);
        if (cDivs) {
            p.setPen(QPen(QColor(255, 255, 255), 1.5));
            p.drawLine(QPointF(152, row3Y + 9), QPointF(155, row3Y + 12));
            p.drawLine(QPointF(155, row3Y + 12), QPointF(160, row3Y + 6));
        }
        p.setFont(makeNodeFont(7.2f, QFont::Normal));
        p.setPen(QColor(226, 232, 240));
        p.drawText(QRectF(166, row3Y, 175, 18), Qt::AlignVCenter | Qt::AlignLeft, "Редактируемые границы (Таблица)");

        // Hint
        p.setFont(makeNodeFont(6.8f, QFont::Normal));
        p.setPen(QColor(100, 116, 139));
        p.drawText(QRectF(10, row3Y, contentW - 14, 18), Qt::AlignRight | Qt::AlignVCenter, "Линии можно двигать в любой момент");

    } else if (curMode == 1) {
        // Single Crop Controls
        ctrlH = 28.0f;
        QRectF ctrlBox(10, ctrlY, contentW, ctrlH);
        p.setPen(QPen(QColor(30, 41, 59), 1.0));
        p.setBrush(QColor(15, 23, 42, 180));
        p.drawRoundedRect(ctrlBox, 4.0, 4.0);

        struct CropPreset { QString label; float w; };
        std::vector<CropPreset> cPresets = {
            {"1:1", 34.0f}, {"16:9", 38.0f}, {"9:16", 38.0f}, {"4:3", 34.0f}, {"3:4", 34.0f}, {"Свободный", 68.0f}, {"Сброс", 52.0f}
        };
        float cpx = 16.0f;
        for (const auto& cp : cPresets) {
            QRectF cpRect(cpx, ctrlY + 4, cp.w, 20);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(23, 33, 49));
            p.drawRoundedRect(cpRect, 3.0, 3.0);
            p.setFont(makeNodeFont(7.0f, QFont::Normal));
            p.setPen(QColor(148, 163, 184));
            p.drawText(cpRect, Qt::AlignCenter, cp.label);
            cpx += cp.w + 4.0f;
        }
    } else if (curMode == 2) {
        // Multiple Frames Controls (3 Rows)
        ctrlH = 76.0f;
        QRectF ctrlBox(10, ctrlY, contentW, ctrlH);
        p.setPen(QPen(QColor(30, 41, 59), 1.0));
        p.setBrush(QColor(15, 23, 42, 180));
        p.drawRoundedRect(ctrlBox, 4.0, 4.0);

        auto frameItems = node.getFrameItems();
        int fCount = static_cast<int>(frameItems.size());
        int selIdx = node.getSelectedFrameIndex();
        const auto* curF = (selIdx >= 0 && selIdx < fCount) ? &frameItems[selIdx] : (!frameItems.empty() ? &frameItems[0] : nullptr);

        // Row 1: Actions & Layout Presets
        float row1Y = ctrlY + 4.0f;
        QRectF btnAddF(14, row1Y, 85, 20);
        p.setPen(QPen(QColor(14, 165, 233), 1.0));
        p.setBrush(QColor(14, 116, 144));
        p.drawRoundedRect(btnAddF, 3.0, 3.0);
        p.setFont(makeNodeFont(7.0f, QFont::Bold));
        p.setPen(QColor(255, 255, 255));
        p.drawText(btnAddF, Qt::AlignCenter, "+ Рамка");

        QRectF btnDupF(103, row1Y, 75, 20);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(23, 33, 49));
        p.drawRoundedRect(btnDupF, 3.0, 3.0);
        p.setFont(makeNodeFont(7.0f, QFont::Normal));
        p.setPen(QColor(148, 163, 184));
        p.drawText(btnDupF, Qt::AlignCenter, "Копия");

        QRectF btnDelF(182, row1Y, 60, 20);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(23, 33, 49));
        p.drawRoundedRect(btnDelF, 3.0, 3.0);
        p.setFont(makeNodeFont(7.0f, QFont::Normal));
        p.setPen(QColor(148, 163, 184));
        p.drawText(btnDelF, Qt::AlignCenter, "Удалить");

        QRectF btnClrF(246, row1Y, 50, 20);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(23, 33, 49));
        p.drawRoundedRect(btnClrF, 3.0, 3.0);
        p.setFont(makeNodeFont(7.0f, QFont::Normal));
        p.setPen(QColor(148, 163, 184));
        p.drawText(btnClrF, Qt::AlignCenter, "Сброс");

        p.setFont(makeNodeFont(6.8f, QFont::Normal));
        p.setPen(QColor(100, 116, 139));
        p.drawText(QRectF(300, row1Y, 48, 20), Qt::AlignVCenter | Qt::AlignLeft, "Сетки:");

        struct LayoutPreset { int r; int c; QString label; float x; };
        std::vector<LayoutPreset> lPresets = {
            {1, 2, "1×2", 350.0f}, {1, 3, "1×3", 374.0f}, {2, 1, "2×1", 398.0f}, {2, 2, "2×2", 422.0f}
        };
        for (const auto& lp : lPresets) {
            QRectF lpRect(lp.x, row1Y, 22, 20);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(23, 33, 49));
            p.drawRoundedRect(lpRect, 3.0, 3.0);
            p.setFont(makeNodeFont(6.5f, QFont::Normal));
            p.setPen(QColor(148, 163, 184));
            p.drawText(lpRect, Qt::AlignCenter, lp.label);
        }

        // Row 2: Selected Frame Dimensions & Aspect Ratios
        float row2Y = ctrlY + 28.0f;
        p.setFont(makeNodeFont(7.0f, QFont::Bold));
        p.setPen(QColor(0, 210, 255));
        p.drawText(QRectF(14, row2Y, 70, 20), Qt::AlignVCenter | Qt::AlignLeft, QString("Рамка #%1:").arg(selIdx + 1));

        // Stepper W: [-] W [+]
        QRectF wMinus(86, row2Y + 1, 16, 18);
        QRectF wVal(104, row2Y + 1, 22, 18);
        QRectF wPlus(128, row2Y + 1, 16, 18);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(30, 41, 59));
        p.drawRoundedRect(wMinus, 2.5, 2.5);
        p.drawRoundedRect(wVal, 2.5, 2.5);
        p.drawRoundedRect(wPlus, 2.5, 2.5);
        p.setFont(makeNodeFont(6.8f, QFont::Bold));
        p.setPen(QColor(241, 245, 249));
        p.drawText(wMinus, Qt::AlignCenter, "-");
        int curWVal = curF ? static_cast<int>(std::round(curF->rect.width() * 100)) : 80;
        p.drawText(wVal, Qt::AlignCenter, QString("%1%").arg(curWVal));
        p.drawText(wPlus, Qt::AlignCenter, "+");

        // Stepper H: [-] H [+]
        QRectF hMinus(148, row2Y + 1, 16, 18);
        QRectF hVal(166, row2Y + 1, 22, 18);
        QRectF hPlus(190, row2Y + 1, 16, 18);
        p.drawRoundedRect(hMinus, 2.5, 2.5);
        p.drawRoundedRect(hVal, 2.5, 2.5);
        p.drawRoundedRect(hPlus, 2.5, 2.5);
        p.drawText(hMinus, Qt::AlignCenter, "-");
        int curHVal = curF ? static_cast<int>(std::round(curF->rect.height() * 100)) : 80;
        p.drawText(hVal, Qt::AlignCenter, QString("%1%").arg(curHVal));
        p.drawText(hPlus, Qt::AlignCenter, "+");

        // Aspect Presets: 1:1, 16:9, 9:16, 4:3, 3:4, Все
        struct AspPreset { QString label; float w; float x; };
        std::vector<AspPreset> aPresets = {
            {"1:1", 26.0f, 212.0f}, {"16:9", 30.0f, 241.0f}, {"9:16", 30.0f, 274.0f},
            {"4:3", 26.0f, 307.0f}, {"3:4", 26.0f, 336.0f}, {"Весь", 36.0f, 365.0f}
        };
        for (const auto& ap : aPresets) {
            QRectF apRect(ap.x, row2Y + 1, ap.w, 18);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(23, 33, 49));
            p.drawRoundedRect(apRect, 3.0, 3.0);
            p.setFont(makeNodeFont(6.5f, QFont::Normal));
            p.setPen(QColor(148, 163, 184));
            p.drawText(apRect, Qt::AlignCenter, ap.label);
        }

        p.setFont(makeNodeFont(6.8f, QFont::DemiBold));
        p.setPen(QColor(0, 210, 255));
        p.drawText(QRectF(404, row2Y, 40, 20), Qt::AlignRight | Qt::AlignVCenter, QString("%1ф").arg(fCount));

        // Row 3: Sub-Grid Division for Selected Frame
        float row3Y = ctrlY + 52.0f;
        int fCols = curF ? curF->cols : 1;
        int fRows = curF ? curF->rows : 1;
        bool hasSub = (fCols > 1 || fRows > 1);

        p.setFont(makeNodeFont(7.0f, QFont::Bold));
        p.setPen(hasSub ? QColor(0, 210, 255) : QColor(148, 163, 184));
        QString subTitle = hasSub ? QString("Сетка %1×%2:").arg(fCols).arg(fRows) : "Сетка:";
        p.drawText(QRectF(14, row3Y, 70, 20), Qt::AlignVCenter | Qt::AlignLeft, subTitle);

        // Col Stepper: [-] cols [+]
        p.setFont(makeNodeFont(6.8f, QFont::Normal));
        p.setPen(QColor(148, 163, 184));
        p.drawText(QRectF(86, row3Y, 42, 20), Qt::AlignVCenter | Qt::AlignLeft, "X(кол):");

        QRectF fcMinus(130, row3Y + 1, 16, 18);
        QRectF fcVal(148, row3Y + 1, 18, 18);
        QRectF fcPlus(168, row3Y + 1, 16, 18);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(30, 41, 59));
        p.drawRoundedRect(fcMinus, 2.5, 2.5);
        p.drawRoundedRect(fcVal, 2.5, 2.5);
        p.drawRoundedRect(fcPlus, 2.5, 2.5);
        p.setFont(makeNodeFont(6.8f, QFont::Bold));
        p.setPen(QColor(241, 245, 249));
        p.drawText(fcMinus, Qt::AlignCenter, "-");
        p.drawText(fcVal, Qt::AlignCenter, QString::number(fCols));
        p.drawText(fcPlus, Qt::AlignCenter, "+");

        // Row Stepper: [-] rows [+]
        p.setFont(makeNodeFont(6.8f, QFont::Normal));
        p.setPen(QColor(148, 163, 184));
        p.drawText(QRectF(190, row3Y, 44, 20), Qt::AlignVCenter | Qt::AlignLeft, "Y(стр):");

        QRectF frMinus(236, row3Y + 1, 16, 18);
        QRectF frVal(254, row3Y + 1, 18, 18);
        QRectF frPlus(274, row3Y + 1, 16, 18);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(30, 41, 59));
        p.drawRoundedRect(frMinus, 2.5, 2.5);
        p.drawRoundedRect(frVal, 2.5, 2.5);
        p.drawRoundedRect(frPlus, 2.5, 2.5);
        p.setFont(makeNodeFont(6.8f, QFont::Bold));
        p.setPen(QColor(241, 245, 249));
        p.drawText(frMinus, Qt::AlignCenter, "-");
        p.drawText(frVal, Qt::AlignCenter, QString::number(fRows));
        p.drawText(frPlus, Qt::AlignCenter, "+");

        // Subcell count badge
        if (hasSub) {
            QRectF subBadge(296, row3Y + 2, 72, 16);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(14, 116, 144));
            p.drawRoundedRect(subBadge, 3.0, 3.0);
            p.setFont(makeNodeFont(6.5f, QFont::Bold));
            p.setPen(QColor(255, 255, 255));
            p.drawText(subBadge, Qt::AlignCenter, QString("%1 ассет.").arg(fCols * fRows));
        }

        // Reset grid button
        QRectF btnRstG(374, row3Y + 1, 68, 18);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(23, 33, 49));
        p.drawRoundedRect(btnRstG, 3.0, 3.0);
        p.setFont(makeNodeFont(6.5f, QFont::Normal));
        p.setPen(QColor(148, 163, 184));
        p.drawText(btnRstG, Qt::AlignCenter, "Сброс 1×1");

    } else if (curMode == 4) {
        // Batch Controls
        ctrlH = 54.0f;
        QRectF ctrlBox(10, ctrlY, contentW, ctrlH);
        p.setPen(QPen(QColor(30, 41, 59), 1.0));
        p.setBrush(QColor(15, 23, 42, 180));
        p.drawRoundedRect(ctrlBox, 4.0, 4.0);

        int sm = node.getBatchSubMode();
        QRectF smCrop(16, ctrlY + 4, 85, 20);
        QRectF smGrid(105, ctrlY + 4, 85, 20);
        p.setPen(QPen(sm == 0 ? QColor(0, 210, 255) : QColor(51, 65, 85), 1.0));
        p.setBrush(sm == 0 ? QColor(14, 116, 144) : QColor(23, 33, 49));
        p.drawRoundedRect(smCrop, 3.0, 3.0);
        p.setFont(makeNodeFont(7.0f, sm == 0 ? QFont::Bold : QFont::Normal));
        p.setPen(sm == 0 ? QColor(255, 255, 255) : QColor(148, 163, 184));
        p.drawText(smCrop, Qt::AlignCenter, "✂️ Срез (Crop)");

        p.setPen(QPen(sm == 1 ? QColor(0, 210, 255) : QColor(51, 65, 85), 1.0));
        p.setBrush(sm == 1 ? QColor(14, 116, 144) : QColor(23, 33, 49));
        p.drawRoundedRect(smGrid, 3.0, 3.0);
        p.setFont(makeNodeFont(7.0f, sm == 1 ? QFont::Bold : QFont::Normal));
        p.setPen(sm == 1 ? QColor(255, 255, 255) : QColor(148, 163, 184));
        p.drawText(smGrid, Qt::AlignCenter, "■ Сетка (Grid)");

        QRectF btnAddB(200, ctrlY + 4, 115, 20);
        p.setPen(QPen(QColor(14, 165, 233), 1.0));
        p.setBrush(QColor(14, 116, 144));
        p.drawRoundedRect(btnAddB, 3.0, 3.0);
        p.setFont(makeNodeFont(7.0f, QFont::Bold));
        p.setPen(QColor(255, 255, 255));
        p.drawText(btnAddB, Qt::AlignCenter, "+ Добавить файлы");

        QRectF btnClrB(321, ctrlY + 4, 85, 20);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(23, 33, 49));
        p.drawRoundedRect(btnClrB, 3.0, 3.0);
        p.setFont(makeNodeFont(7.0f, QFont::Normal));
        p.setPen(QColor(148, 163, 184));
        p.drawText(btnClrB, Qt::AlignCenter, "🗑 Очистить");

        // Row 2: File Navigation & Individual settings
        float row2Y = ctrlY + 28.0f;
        int bCount = static_cast<int>(node.getBatchFiles().size());
        int bIdx = node.getSelectedBatchIndex() + 1;

        QRectF navBox(16, row2Y, 110, 20);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(19, 27, 41));
        p.drawRoundedRect(navBox, 3.0, 3.0);

        QRectF bLeft(16, row2Y, 24, 20);
        QRectF bTxt(40, row2Y, 62, 20);
        QRectF bRight(102, row2Y, 24, 20);
        p.setFont(makeNodeFont(7.0f, QFont::Bold));
        p.setPen(QColor(56, 189, 248));
        p.drawText(bLeft, Qt::AlignCenter, "◀");
        p.drawText(bRight, Qt::AlignCenter, "▶");
        p.setFont(makeNodeFont(6.8f, QFont::Normal));
        p.setPen(QColor(226, 232, 240));
        p.drawText(bTxt, Qt::AlignCenter, bCount > 0 ? QString("%1 / %2").arg(bIdx).arg(bCount) : "Пусто");

        // Individual Grid Settings checkbox
        bool indGrid = node.isIndividualGridSettings();
        QRectF cbInd(135, row2Y + 4, 12, 12);
        p.setPen(QPen(QColor(71, 85, 105), 1.0));
        p.setBrush(indGrid ? QColor(14, 165, 233) : QColor(30, 41, 59));
        p.drawRoundedRect(cbInd, 2.0, 2.0);
        if (indGrid) {
            p.setPen(QPen(QColor(255, 255, 255), 1.5));
            p.drawLine(QPointF(137, row2Y + 10), QPointF(140, row2Y + 13));
            p.drawLine(QPointF(140, row2Y + 13), QPointF(145, row2Y + 7));
        }
        p.setFont(makeNodeFont(7.0f, QFont::Normal));
        p.setPen(QColor(226, 232, 240));
        p.drawText(QRectF(151, row2Y, 120, 20), Qt::AlignVCenter | Qt::AlignLeft, "Индивидуальная сетка");

        QRectF btnAppAll(276, row2Y, 110, 20);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(23, 33, 49));
        p.drawRoundedRect(btnAppAll, 3.0, 3.0);
        p.setFont(makeNodeFont(6.8f, QFont::Normal));
        p.setPen(QColor(148, 163, 184));
        p.drawText(btnAppAll, Qt::AlignCenter, "Применить ко всем");

        QRectF btnRstCur(392, row2Y, 80, 20);
        p.setPen(QPen(QColor(51, 65, 85), 1.0));
        p.setBrush(QColor(23, 33, 49));
        p.drawRoundedRect(btnRstCur, 3.0, 3.0);
        p.setFont(makeNodeFont(6.8f, QFont::Normal));
        p.setPen(QColor(148, 163, 184));
        p.drawText(btnRstCur, Qt::AlignCenter, "Сброс");
    }

    // 3. Bottom Slices Drawer Layout
    bool drawerExpanded = node.isSlicesDrawerExpanded();
    float drawerH = drawerExpanded ? 136.0f : 28.0f;
    float drawerY = nh - drawerH - 8.0f;

    // 4. Central Image Box Coordinates
    float imageBoxY = ctrlY + (ctrlH > 0 ? (ctrlH + 6.0f) : 0.0f);
    float imageBoxH = std::max(60.0f, drawerY - imageBoxY - 8.0f);
    QRectF dropZone(10, imageBoxY, contentW, imageBoxH);

    p.setPen(QPen(QColor(43, 58, 80), 1.0));
    p.setBrush(QColor(11, 16, 26));
    p.drawRoundedRect(dropZone, 5.0, 5.0);

    std::string imgPath = node.getImagePathA();
    if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
        QImage imgFile(QString::fromStdString(imgPath));
        if (!imgFile.isNull()) {
            p.save();
            QPainterPath clip;
            clip.addRoundedRect(dropZone.adjusted(2, 2, -2, -2), 4.0, 4.0);
            p.setClipPath(clip);

            QImage scaled = imgFile.scaled(dropZone.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
            QRectF tr(
                dropZone.x() + (dropZone.width() - scaled.width()) * 0.5f,
                dropZone.y() + (dropZone.height() - scaled.height()) * 0.5f,
                scaled.width(), scaled.height()
            );
            p.drawImage(tr, scaled);

            // LIVE OVERLAY ON IMAGE
            if (curMode == 2) {
                // MULTIPLE FRAMES OVERLAY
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

                    // Inner sub-grid lines if subdivided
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

                    // Corner brackets for selected frame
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

                    // Frame badge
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
                float cx = tr.x() + node.getCropX() * tr.width();
                float cy = tr.y() + node.getCropY() * tr.height();
                float cw = node.getCropW() * tr.width();
                float ch = node.getCropH() * tr.height();
                QRectF overRect(cx, cy, cw, ch);

                // Outer cyan border
                p.setPen(QPen(QColor(0, 210, 255), 1.8));
                p.setBrush(Qt::NoBrush);
                p.drawRect(overRect);

                // 4 Corner brackets: ⌜ ⌝ ⌞ ⌟
                float cornerLen = 10.0f;
                p.setPen(QPen(QColor(255, 255, 255), 2.5, Qt::SolidLine, Qt::SquareCap));
                // NW
                p.drawLine(QPointF(cx, cy), QPointF(cx + cornerLen, cy));
                p.drawLine(QPointF(cx, cy), QPointF(cx, cy + cornerLen));
                // NE
                p.drawLine(QPointF(cx + cw, cy), QPointF(cx + cw - cornerLen, cy));
                p.drawLine(QPointF(cx + cw, cy), QPointF(cx + cw, cy + cornerLen));
                // SW
                p.drawLine(QPointF(cx, cy + ch), QPointF(cx + cornerLen, cy + ch));
                p.drawLine(QPointF(cx, cy + ch), QPointF(cx, cy + ch - cornerLen));
                // SE
                p.drawLine(QPointF(cx + cw, cy + ch), QPointF(cx + cw - cornerLen, cy + ch));
                p.drawLine(QPointF(cx + cw, cy + ch), QPointF(cx + cw, cy + ch - cornerLen));

                // 4 Edge handles
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(255, 255, 255));
                p.drawRoundedRect(QRectF(cx + cw * 0.5f - 6.0f, cy - 2.5f, 12.0f, 5.0f), 2.0, 2.0); // Top
                p.drawRoundedRect(QRectF(cx + cw * 0.5f - 6.0f, cy + ch - 2.5f, 12.0f, 5.0f), 2.0, 2.0); // Bottom
                p.drawRoundedRect(QRectF(cx - 2.5f, cy + ch * 0.5f - 6.0f, 5.0f, 12.0f), 2.0, 2.0); // Left
                p.drawRoundedRect(QRectF(cx + cw - 2.5f, cy + ch * 0.5f - 6.0f, 5.0f, 12.0f), 2.0, 2.0); // Right

                // Grid dividers and numbered cell badges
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

            // Floating Action Pills at bottom-right of image
            float pillX = dropZone.right() - 94.0f;
            float pillY = dropZone.bottom() - 26.0f;
            QRectF pillGroup(pillX, pillY, 86.0f, 20.0f);
            p.setPen(QPen(QColor(51, 65, 85), 1.0));
            p.setBrush(QColor(15, 23, 42, 230));
            p.drawRoundedRect(pillGroup, 4.0, 4.0);

            // 4 icons: [Copy], [Edit/Pen], [AI Magic], [Collapse Arrow]
            p.setFont(makeNodeFont(7.0f, QFont::Normal));
            p.setPen(QColor(148, 163, 184));
            p.drawText(QRectF(pillX, pillY, 21, 20), Qt::AlignCenter, "📋");
            p.drawText(QRectF(pillX + 21, pillY, 21, 20), Qt::AlignCenter, "✏️");
            p.drawText(QRectF(pillX + 42, pillY, 21, 20), Qt::AlignCenter, "✨");
            p.drawText(QRectF(pillX + 63, pillY, 21, 20), Qt::AlignCenter, drawerExpanded ? "▲" : "▼");

            if (node.isImageAreaHovered()) {
                drawImageActionBar(p, dropZone, node.getHoveredImageActionBtn());
            }
        }
    } else {
        p.setFont(makeNodeFont(9.0f));
        p.setPen(QColor(148, 163, 184));
        p.drawText(dropZone, Qt::AlignCenter, "🖼️ Drop image or click to browse");
    }

    // 5. Bottom Assets / Slices Drawer Rendering
    // Drawer Header
    p.setFont(makeNodeFont(8.0f, QFont::Bold));
    p.setPen(QColor(0, 210, 255));
    p.drawText(QRectF(10, drawerY, 160, 20), Qt::AlignVCenter | Qt::AlignLeft, QString("● Сетка ассетов (%1 шт.)").arg(totalAssets));

    // Asset Name Box
    p.setFont(makeNodeFont(7.5f, QFont::Normal));
    p.setPen(QColor(148, 163, 184));
    float assetNameX = 10 + contentW - 180.0f;
    p.drawText(QRectF(assetNameX, drawerY, 70, 20), Qt::AlignVCenter | Qt::AlignRight, "Имя ассета:");
    QRectF nameInputBox(assetNameX + 75.0f, drawerY + 1, 105.0f, 18.0f);
    p.setPen(QPen(QColor(51, 65, 85), 1.0));
    p.setBrush(QColor(9, 14, 24));
    p.drawRoundedRect(nameInputBox, 3.0, 3.0);
    p.setFont(makeNodeFont(7.2f, QFont::DemiBold));
    p.setPen(QColor(241, 245, 249));
    p.drawText(nameInputBox.adjusted(4, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, QString::fromStdString(node.getAssetName()));

    if (drawerExpanded) {
        // Actions row
        float btnRowY = drawerY + 22.0f;
        // [✓] Include original checkbox
        bool incOrig = node.isIncludeOriginal();
        QRectF cbOrig(10, btnRowY + 3, 12, 12);
        p.setPen(QPen(QColor(71, 85, 105), 1.0));
        p.setBrush(incOrig ? QColor(14, 165, 233) : QColor(30, 41, 59));
        p.drawRoundedRect(cbOrig, 2.0, 2.0);
        if (incOrig) {
            p.setPen(QPen(QColor(255, 255, 255), 1.5));
            p.drawLine(QPointF(12, btnRowY + 9), QPointF(15, btnRowY + 12));
            p.drawLine(QPointF(15, btnRowY + 12), QPointF(20, btnRowY + 6));
        }
        p.setFont(makeNodeFont(7.2f, QFont::Normal));
        p.setPen(QColor(226, 232, 240));
        p.drawText(QRectF(26, btnRowY, 130, 18), Qt::AlignVCenter | Qt::AlignLeft, "Включить оригинал");

        // [ ⬇ Скачать все (ZIP) ] button
        QRectF btnZip(165, btnRowY, 130, 20);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(2, 132, 199));
        p.drawRoundedRect(btnZip, 4.0, 4.0);
        p.setFont(makeNodeFont(7.2f, QFont::Bold));
        p.setPen(QColor(255, 255, 255));
        p.drawText(btnZip, Qt::AlignCenter, "⬇ Скачать все (ZIP)");

        // [ 📋 Отправить в заметку ] button
        QRectF btnNote(302, btnRowY, 140, 20);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(13, 148, 136));
        p.drawRoundedRect(btnNote, 4.0, 4.0);
        p.setFont(makeNodeFont(7.2f, QFont::Bold));
        p.setPen(QColor(255, 255, 255));
        p.drawText(btnNote, Qt::AlignCenter, "📋 Отправить в заметку");

        // Slices strip container
        float stripY = drawerY + 46.0f;
        float stripH = 80.0f;
        QRectF stripBox(10, stripY, contentW, stripH);
        p.setPen(QPen(QColor(30, 41, 59), 1.0));
        p.setBrush(QColor(9, 14, 24));
        p.drawRoundedRect(stripBox, 5.0, 5.0);

        // Thumbnail cards for each slice
        if (!imgPath.empty() && QFile::exists(QString::fromStdString(imgPath))) {
            QImage srcImg(QString::fromStdString(imgPath));
            auto slices = node.computeGridSliceRects();
            float cardX = 16.0f;
            float cardW = 56.0f;
            float cardH = 68.0f;

            for (size_t i = 0; i < slices.size() && (cardX + cardW <= 10 + contentW - 6.0f); ++i) {
                QRectF cRect(cardX, stripY + 6.0f, cardW, cardH);
                p.setPen(QPen(QColor(51, 65, 85), 1.0));
                p.setBrush(QColor(19, 27, 41));
                p.drawRoundedRect(cRect, 4.0, 4.0);

                // Draw cropped thumbnail inside card
                if (!srcImg.isNull()) {
                    QRectF normR = slices[i].first;
                    int sx = std::clamp(static_cast<int>(normR.x() * srcImg.width()), 0, srcImg.width() - 1);
                    int sy = std::clamp(static_cast<int>(normR.y() * srcImg.height()), 0, srcImg.height() - 1);
                    int sw = std::clamp(static_cast<int>(normR.width() * srcImg.width()), 1, srcImg.width() - sx);
                    int sh = std::clamp(static_cast<int>(normR.height() * srcImg.height()), 1, srcImg.height() - sy);

                    QImage sub = srcImg.copy(sx, sy, sw, sh);
                    if (!sub.isNull()) {
                        p.save();
                        QPainterPath cClip;
                        cClip.addRoundedRect(cRect.adjusted(2, 2, -2, -18), 3.0, 3.0);
                        p.setClipPath(cClip);
                        QImage scaledSub = sub.scaled(QSize(cardW - 4, cardH - 22), Qt::KeepAspectRatio, Qt::SmoothTransformation);
                        QRectF subR(cRect.x() + (cRect.width() - scaledSub.width()) * 0.5f, cRect.y() + 2.0f, scaledSub.width(), scaledSub.height());
                        p.drawImage(subR, scaledSub);
                        p.restore();
                    }
                }

                // Top-left badge #N
                QRectF numB(cardX + 3.0f, stripY + 9.0f, 16.0f, 12.0f);
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(15, 23, 42, 220));
                p.drawRoundedRect(numB, 2.0, 2.0);
                p.setFont(makeNodeFont(6.5f, QFont::Bold));
                p.setPen(QColor(241, 245, 249));
                p.drawText(numB, Qt::AlignCenter, QString("#%1").arg(i + 1));

                // Bottom label (r1c1, r1c2...)
                QRectF lblBox(cardX + 2.0f, stripY + cardH - 10.0f, cardW - 4.0f, 14.0f);
                p.setFont(makeNodeFont(6.5f, QFont::Normal));
                p.setPen(QColor(148, 163, 184));
                p.drawText(lblBox, Qt::AlignVCenter | Qt::AlignLeft, slices[i].second);

                cardX += cardW + 8.0f;
            }
        }
    }
}

} // namespace Rendering::Nodes
