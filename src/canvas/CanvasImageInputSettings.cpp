#include "CanvasWidgetSupport.h"
#include "ImageInputLayout.h"
#include <QImageReader>
#include <QCursor>
#include "app/UnifiedMenuStyle.h"
namespace UI {
bool CanvasWidget::handleImageInputSettingsPress(const std::shared_ptr<Canvas::NodeEntity> &n, float x,
                                                 float y, QMouseEvent *event, const Canvas::Point2D &world) {
    using L = Canvas::ImageInputLayout;
    L l(*n);
    int c = l.controlAt(QPointF(x, y), n->getImageInputMode());
    bool handled = true;
    if (c == L::FullscreenToggle) { // fullscreen editing = the node docked "Full" with its fullscreen layout
        if (n->isHosted() && n->dockSlot() == Canvas::DockSlot::Full)
            returnNodeToCanvas(n);
        else
            dockNode(n, Canvas::DockSlot::Full);
        return true;
    }
    if (c == L::FullscreenPanelDrag) { // drag the floating settings panel by its title
        setProperty("inputPanelDragNode", QVariant::fromValue(qulonglong(n->getId())));
        setProperty("inputPanelDragStartX", world.x);
        setProperty("inputPanelDragStartY", world.y);
        setProperty("inputPanelDragOriginX", l.fsPanel.x());
        setProperty("inputPanelDragOriginY", l.fsPanel.y());
        return true;
    }
    if (c == L::BatchCrop || c == L::BatchGrid)
        n->setBatchSubMode(c == L::BatchCrop ? 0 : 1);
    else if (c == L::Individual)
        n->setIndividualGridSettings(!n->isIndividualGridSettings());
    else if (c == L::ApplyAll)
        n->applyCurrentGridToAll();
    else if (c == L::ResetCurrent)
        n->resetGridForCurrent();
    else if (c == L::BorderMode)
        n->setImageInputSetting("grid_border_mode",
                                n->getImageInputSetting("grid_border_mode", "inner") == "inner" ? "all"
                                                                                                : "inner");
    else if (c == L::GridSubModeToggle) {
        bool on = !n->isCustomDividersEnabled();
        n->setCustomDividersEnabled(on);
        if (on)
            for (auto [key, count] : std::vector<std::pair<std::string, int>>{
                     {"grid_col_dividers", n->getGridCols()}, {"grid_row_dividers", n->getGridRows()}}) {
                QJsonArray values;
                for (int i = 1; i < count; ++i)
                    values.append(double(i) / count);
                n->setImageInputSetting(key,
                                        QJsonDocument(values).toJson(QJsonDocument::Compact).toStdString());
            }
    } else if (c == L::ToggleBorderThick)
        n->setBorderThicknessEnabled(!n->isBorderThicknessEnabled());
    else if (c == L::BorderMinus || c == L::BorderPlus) {
        int value = QString::fromStdString(n->getImageInputSetting("grid_border_width", "2")).toInt();
        n->setImageInputSetting("grid_border_width",
                                std::to_string(std::clamp(value + (c == L::BorderPlus ? 4 : -4), 0, 200)));
        n->setBorderThicknessEnabled(true);
    } else if (c == L::RowsMinus || c == L::RowsPlus || c == L::ColsMinus || c == L::ColsPlus) {
        if (c == L::RowsMinus || c == L::RowsPlus)
            n->setGridRows(n->getGridRows() + (c == L::RowsPlus ? 1 : -1));
        else
            n->setGridCols(n->getGridCols() + (c == L::ColsPlus ? 1 : -1));
        n->setCustomDividersEnabled(false);
        n->setImageInputSetting("grid_col_dividers","[]");
        n->setImageInputSetting("grid_row_dividers","[]");
    } else if (c == L::GridPresetsMenu || (c >= L::PresetBase && c < L::PresetBase + 3)) {
        int rows=0,cols=0;
        if(c==L::GridPresetsMenu) {
            QMenu menu(QString::fromUtf8("Шаблоны сетки"),this);
            const auto group=[&](const QString& title,std::initializer_list<std::pair<int,int>> values) {
                if(!menu.actions().isEmpty())menu.addSeparator();
                auto* heading=menu.addAction(title);heading->setEnabled(false);
                auto font=heading->font();font.setBold(true);heading->setFont(font);
                for(auto [r,c]:values) {
                    auto* action=menu.addAction(QString("%1×%2").arg(r).arg(c));
                    action->setData(QPoint(r,c));action->setCheckable(true);
                    action->setChecked(r==n->getGridRows()&&c==n->getGridCols());
                }
            };
            group(QString::fromUtf8("Квадратные"),{{2,2},{3,3},{4,4},{5,5}});
            group(QString::fromUtf8("Горизонтальные"),{{2,3},{3,4},{4,5}});
            group(QString::fromUtf8("Вертикальные"),{{3,2},{4,3},{5,4}});
            group(QString::fromUtf8("Другие"),{{1,1},{2,1}});
            menu.addSeparator();menu.addAction(QString::fromUtf8("Сбросить обрезку"))->setData(QPoint(0,0));
            applyGlassSurface(&menu,UI::UnifiedMenuStyle::radius);
            UI::PopupMotion::prepareMenu(&menu);
            auto* selected=menu.exec(event?event->globalPosition().toPoint():QCursor::pos());
            if(!selected||m_scene.getEntity(n->getId())!=n)return true;
            const auto dimensions=selected->data().toPoint();rows=dimensions.x();cols=dimensions.y();
        } else {
            const auto dimensions=L::quickGrids[c-L::PresetBase];rows=dimensions.first;cols=dimensions.second;
        }
        if (rows) {
            n->setGridRows(rows);
            n->setGridCols(cols);
        } else
            n->setCropBounds(0, 0, 1, 1);
        n->setCustomDividersEnabled(false);
        n->setImageInputSetting("grid_col_dividers","[]");
        n->setImageInputSetting("grid_row_dividers","[]");
        n->clearSelectedGridCells();
    } else if (c >= L::AspectBase && c < L::AspectBase + 6) {
        int i = c - L::AspectBase;
        if (i == 5)
            n->setCropBounds(0, 0, 1, 1);
        else {
            QImageReader reader(QString::fromStdString(n->getImagePathA()));
            const auto size = reader.size();
            const double aspects[]{1, 16. / 9, 9. / 16, 4. / 3, 3. / 4};
            double ratio = aspects[i] * (size.isValid() ? double(size.height()) / size.width() : 1);
            double w = std::min(1., ratio), h = std::min(1., 1. / ratio);
            n->setCropBounds(float((1 - w) / 2), float((1 - h) / 2), float(w), float(h));
        }
    } else if (c == L::FrameToolRect || c == L::FrameToolPolygon) {
        n->setFrameTool(c == L::FrameToolPolygon ? "polygon" : "frame");
        n->setPolygonDraft({});
    } else if (c == L::FrameAdd) {
        if (n->getFrameTool() == "polygon")
            n->addPolygonFrame({{.2, .2}, {.8, .2}, {.8, .8}, {.2, .8}});
        else
            n->addFrame(QRectF(.2, .2, .6, .6));
    }
    else if (c == L::FrameDuplicate)
        n->duplicateSelectedFrame();
    else if (c == L::FrameDelete)
        n->deleteSelectedFrame();
    else if (c == L::FrameClear)
        n->clearAllFrames();
    else if (c >= L::FramePresetBase && c < L::FramePresetBase + 5) {
        auto [rows, cols] = L::grids[c - L::FramePresetBase + 1];
        n->updateSelectedFrameGrid(cols,rows);
    } else if (c >= L::FrameColsMinus && c <= L::FrameRowsPlus) {
        auto frames = n->getFrameItems();
        int i = n->getSelectedFrameIndex();
        if (i >= 0 && i < int(frames.size())) {
            auto f = frames[i];
            int cols = f.cols, rows = f.rows;
            if (c == L::FrameColsMinus)
                --cols;
            if (c == L::FrameColsPlus)
                ++cols;
            if (c == L::FrameRowsMinus)
                --rows;
            if (c == L::FrameRowsPlus)
                ++rows;
            n->updateSelectedFrameGrid(std::clamp(cols, 1, 20), std::clamp(rows, 1, 20));
        }
    } else
        handled = false;
    if (!handled)
        return false;
    n->setGeneratedSlicePaths({});
    n->setProperty("input_revision", std::to_string(std::stoull(n->getProperty("input_revision", "0")) + 1));
    n->markDirty();
    m_imageRenderer->getNodeUiRenderer().invalidateNode(n->getId());
    update();
    scheduleImageInputPreview(n);
    return true;
}
} // namespace UI
