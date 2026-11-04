#pragma once
#include "ImageInputLayout.h"
#include <QPolygonF>
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>

namespace Canvas {
struct ImageInputPreviewHit {
    int handle{-1};
    int frame{-1};
    QRectF bounds;
};
// Pointer hover and press share exactly the same fitted source and hit regions.
// This geometry contract owns no decoded images or GUI state.
struct ImageInputPreviewGeometry {
    const NodeEntity &node;
    ImageInputLayout layout;
    QRectF image;
    ImageInputPreviewGeometry(const NodeEntity &node, const QSize &source)
        : node(node), layout(node), image(layout.imageRect(source)) {}
    QRectF viewRect(const QRectF &bounds) const {
        return {image.x() + bounds.x() * image.width(), image.y() + bounds.y() * image.height(),
                bounds.width() * image.width(), bounds.height() * image.height()};
    }
    static std::vector<double> cuts(int count,const std::vector<float>& saved={}) {
        std::vector<double> result;
        if(saved.size()==size_t(count-1))for(float value:saved)result.push_back(std::clamp(double(value),.001,.999));
        else for(int i=1;i<count;++i)result.push_back(double(i)/count);
        std::sort(result.begin(),result.end());return result;
    }
    std::vector<double> gridCuts(bool row) const {
        const auto values=QJsonDocument::fromJson(QByteArray::fromStdString(node.getImageInputSetting(
            row?"grid_row_dividers":"grid_col_dividers","[]"))).array();
        std::vector<float> saved;for(const auto& value:values)saved.push_back(float(value.toDouble()));
        return cuts(row?node.getGridRows():node.getGridCols(),saved);
    }
    QPointF viewPoint(const QPointF& normalized) const {
        return {image.x()+normalized.x()*image.width(),image.y()+normalized.y()*image.height()};
    }
    static double segmentDistance(const QPointF& p,const QPointF& a,const QPointF& b,double* along=nullptr) {
        const QPointF d=b-a;const double length2=d.x()*d.x()+d.y()*d.y();
        double t=length2>0?((p.x()-a.x())*d.x()+(p.y()-a.y())*d.y())/length2:0;
        t=std::clamp(t,0.,1.);if(along)*along=t;
        const QPointF closest=a+d*t;return std::hypot(p.x()-closest.x(),p.y()-closest.y());
    }
    QPolygonF viewPolygon(const std::vector<QPointF>& points) const {
        QPolygonF result;for(const auto& pt:points)result<<viewPoint(pt);return result;
    }
    // Check mark that finishes the N-gon under construction, next to its last point.
    QRectF polyFinishRect(const std::vector<QPointF>& draft) const {
        const auto last=viewPoint(draft.back());constexpr double size=26;
        const auto zone=layout.dropZone();
        return {std::clamp(last.x()+10,zone.left()+4,zone.right()-size-4),std::clamp(last.y()-size-10,zone.top()+4,zone.bottom()-size-4),size,size};
    }
    QRectF frameTool(const QRectF& frame,int index,int count=5) const {
        const auto view=viewRect(frame);
        const double size=24,gap=4,width=count*size+(count-1)*gap;
        const auto zone=layout.dropZone();
        const double left=std::clamp(view.center().x()-width/2,zone.left()+4,std::max(zone.left()+4,zone.right()-width-4));
        // Outside the frame, above it; below it when the frame touches the top of the image.
        const bool above=view.top()-size-5>=image.top();
        const double wanted=above?view.top()-size-5:view.bottom()+5;
        const double top=std::clamp(wanted,zone.top()+2,std::max(zone.top()+2,zone.bottom()-size-2));
        return {left+index*(size+gap),top,size,size};
    }
    int frameToolAt(const QPointF& point) const {
        if(!image.isValid())return -1;
        const auto frames=node.getFrameItems();const auto index=node.getSelectedFrameIndex();
        if(layout.effectiveMode==2 && index>=0 && index<int(frames.size())) {
            const int count=frames[index].polygon.empty()?6:2;
            for(int i=0;i<count;++i)if(frameTool(frames[index].rect,i,count).contains(point))return i;
        }
        return -1;
    }
    int frameHandle(const QRectF &bounds, const QPointF &point) const {
        const auto view = viewRect(bounds);
        const QPointF anchors[]{view.topLeft(),
                                view.topRight(),
                                view.bottomRight(),
                                view.bottomLeft(),
                                {view.center().x(), view.top()},
                                {view.center().x(), view.bottom()},
                                {view.left(), view.center().y()},
                                {view.right(), view.center().y()}};
        for (int i = 0; i < 4; ++i)
            if (std::abs(point.x() - anchors[i].x()) < 10 && std::abs(point.y() - anchors[i].y()) < 10)
                return i;
        if (point.x() >= view.left() && point.x() <= view.right()) {
            if (std::abs(point.y() - view.top()) < 10)
                return 4;
            if (std::abs(point.y() - view.bottom()) < 10)
                return 5;
        }
        if (point.y() >= view.top() && point.y() <= view.bottom()) {
            if (std::abs(point.x() - view.left()) < 10)
                return 6;
            if (std::abs(point.x() - view.right()) < 10)
                return 7;
        }
        return view.contains(point) ? 8 : -1;
    }
    ImageInputPreviewHit hit(const QPointF &point) const {
        if(!image.isValid())return {};
        if(layout.fullscreen && layout.fsPanel.contains(point))return {}; // the floating panel is not part of the image
        const int tool=frameToolAt(point);
        if(tool>=0)return {300+tool,node.getSelectedFrameIndex(),{}};
        if(layout.effectiveMode==2) {
            const auto draft=node.getPolygonDraft();
            if(draft.size()>=3) {
                if(polyFinishRect(draft).contains(point))return {310,-1,{}};
                if(std::hypot(point.x()-viewPoint(draft[0]).x(),point.y()-viewPoint(draft[0]).y())<9)return {320,-1,{}};
            }
        }
        if (!layout.dropZone().contains(point) ||
            !image.adjusted(-10, -10, 10, 10).contains(point) || layout.mode == 0)
            return {};
        const auto crop = QRectF(node.getCropX(), node.getCropY(), node.getCropW(), node.getCropH());
        if (layout.effectiveMode == 3 && node.isCustomDividersEnabled()) {
            for (int axis = 0; axis < 2; ++axis) {
                const auto cuts = gridCuts(axis!=0);
                const auto norm =
                    axis ? (point.y() - image.y()) / image.height() : (point.x() - image.x()) / image.width();
                const auto orth =
                    axis ? (point.x() - image.x()) / image.width() : (point.y() - image.y()) / image.height();
                if (orth < (axis ? crop.left() : crop.top()) || orth > (axis ? crop.right() : crop.bottom()))
                    continue;
                for (int i = 0; i < cuts.size(); ++i) {
                    const auto position = (axis ? crop.y() : crop.x()) +
                                          cuts[i] * (axis ? crop.height() : crop.width());
                    if (std::abs(norm - position) * (axis ? image.height() : image.width()) < 7)
                        return {(axis ? 200 : 100) + i, -1, crop};
                }
            }
        }
        if (layout.effectiveMode == 2) {
            const auto items = node.getFrameItems();
            const auto selected = node.getSelectedFrameIndex();
            const bool selectedPolygon = selected >= 0 && selected < int(items.size()) && !items[selected].polygon.empty();
            auto containsFrame = [&](int i) {
                return items[i].polygon.empty() ? viewRect(items[i].rect).contains(point)
                                                : viewPolygon(items[i].polygon).containsPoint(point, Qt::OddEvenFill);
            };
            if (selectedPolygon) {
                const auto& poly = items[selected].polygon;
                for (int i = 0; i < int(poly.size()); ++i) {
                    const auto v = viewPoint(poly[i]);
                    if (std::hypot(point.x() - v.x(), point.y() - v.y()) < 9)
                        return {400 + i, selected, items[selected].rect};
                }
                for (int i = 0; i < int(poly.size()); ++i)
                    if (segmentDistance(point, viewPoint(poly[i]), viewPoint(poly[(i + 1) % poly.size()])) < 7)
                        return {700 + i, selected, items[selected].rect};
            }
            if (!selectedPolygon && selected >= 0 && selected < int(items.size())) {
                const int handle = frameHandle(items[selected].rect, point);
                if (handle >= 0 && handle < 8)
                    return {handle, selected, items[selected].rect};
            }
            // Other frames select on click; an N-gon is picked by its inside.
            for (int i = int(items.size()) - 1; i >= 0; --i)
                if (containsFrame(i)) {
                    if (i != selected)
                        return {10, i, items[i].rect};
                    break;
                }
            if (selectedPolygon)
                return containsFrame(selected) ? ImageInputPreviewHit{8, selected, items[selected].rect} : ImageInputPreviewHit{};
            std::vector<QRectF> frames;
            for (const auto& item : items)
                frames.push_back(item.rect);
            // Only the active frame exposes resize handles.
            if(selected>=0&&selected<int(frames.size())){
                const int handle=frameHandle(frames[selected],point);
                if(handle>=0&&handle<8)return {handle,selected,frames[selected]};
            }
            if (selected >= 0 && selected < int(frames.size())) {
                const auto& frame=items[selected];
                const auto view=viewRect(frame.rect);
                if(view.adjusted(8,8,-8,-8).contains(point))for(int axis=0;axis<2;++axis) {
                    const auto dividers=cuts(axis?frame.rows:frame.cols,axis?frame.rowDividers:frame.colDividers);
                    for(int i=0;i<int(dividers.size());++i) {
                        const auto position=(axis?view.top():view.left())+dividers[i]*(axis?view.height():view.width());
                        if(std::abs((axis?point.y():point.x())-position)<7)return {(axis?200:100)+i,selected,frame.rect};
                    }
                }
                const auto handle = frameHandle(frames[selected], point);
                if (handle >= 0)
                    return {handle, selected, frames[selected]};
            }
            for (int i = int(frames.size()) - 1; i >= 0; --i) {
                if (!items[i].polygon.empty())
                    continue;
                const auto handle = frameHandle(frames[i], point);
                if (handle >= 0)
                    return {10, i, frames[i]};
            }
            return {};
        }
        return {frameHandle(crop, point), -1, crop};
    }
    Qt::CursorShape cursorAt(const QPointF &point) const {
        const auto control = layout.controlAt(point, layout.mode);
        if (control == ImageInputLayout::PreviewSettingsDivider)
            return Qt::SizeVerCursor;
        if (control == ImageInputLayout::AssetNameField)
            return Qt::IBeamCursor;
        if (control >= 0)
            return Qt::PointingHandCursor;
        if (!image.isValid() || !layout.dropZone().contains(point))
            return Qt::ArrowCursor;
        if (layout.mode == 0)
            return image.contains(point) ? Qt::OpenHandCursor : Qt::ArrowCursor;
        const auto handle = hit(point).handle;
        if(handle==10)return Qt::PointingHandCursor;
        if(handle>=700)return Qt::CrossCursor;
        if(handle>=400)return Qt::SizeAllCursor;
        if(handle>=300)return Qt::PointingHandCursor;
        if (handle >= 200 || handle == 4 || handle == 5)
            return Qt::SizeVerCursor;
        if (handle >= 100 || handle == 6 || handle == 7)
            return Qt::SizeHorCursor;
        if (handle == 0 || handle == 2)
            return Qt::SizeFDiagCursor;
        if (handle == 1 || handle == 3)
            return Qt::SizeBDiagCursor;
        if (handle == 8)
            return Qt::SizeAllCursor;
        return layout.effectiveMode == 2 && image.contains(point) ? Qt::CrossCursor : Qt::ArrowCursor;
    }
};
} // namespace Canvas
