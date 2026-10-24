#include "ImageEditorPaintSupport.h"
namespace Rendering::Nodes {
void paintEditorOutputToolbar(const ImageEditorPaintContext &state) {
    auto &p=state.p; const auto &node=state.node; const auto &layout=state.layout;
    if (!node.isSequenceMode()) {
        p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(30,41,59));
        p.drawRoundedRect(QRectF(layout.rightX,layout.contentY,layout.rightW,26),4,4);
        p.setPen(UI::Theme::color(203,216,231));p.setFont(makeNodeFont(8.5f,QFont::Bold));
        p.drawText(QRectF(layout.rightX+8,layout.contentY,layout.rightW-66,26),Qt::AlignVCenter,UI::I18n::text("Output Images"));
        state.iconButton(layout.previewSizeButton(true,false),UI::IconType::Minus,96);
        state.iconButton(layout.previewSizeButton(true,true),UI::IconType::Plus,97);
        return;
    }
    const QColor ice=UI::Theme::color(203,216,231);
    auto button=[&](QRectF rect,UI::IconType icon,int id) {
        p.setPen(Qt::NoPen);
        p.setBrush(UI::Theme::color(node.getHoveredEditorControl()==id?QColor(40,57,75):QColor(27,39,55)));
        p.drawRoundedRect(rect,4,4);
        state.icon(rect.adjusted(2,2,-2,-2),icon,ice);
    };
    if(node.isSequenceMode()) {
        const QRectF header(layout.rightX,layout.contentY,layout.rightW,26);
        p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(30,41,59));p.drawRoundedRect(header,4,4);
        p.setFont(makeNodeFont(8.5f,QFont::Bold));p.setPen(ice);
        p.drawText(header.adjusted(8,0,-8,0),Qt::AlignLeft|Qt::AlignVCenter,UI::I18n::text("Output Images"));
        const auto &images=node.getEditorOutputImages();
        const int count=Canvas::EditorCanvasPaging::outputCount(node);
        int done=0,selected=0;
        for(int i=0;i<count;++i){if(i<int(images.size())&&!images[i].empty()&&QFile::exists(QString::fromStdString(images[i])))++done;if(node.isEditorOutputChecked(i))++selected;}
        p.setFont(makeNodeFont(7.5f));p.setPen(UI::Theme::color(148,163,184));
        p.drawText(QRectF(layout.rightX+120,layout.contentY,std::max(32.f,layout.rightW-296),26),Qt::AlignVCenter,UI::I18n::text(QString("Total: %1   Done: %2   Selected: %3").arg(count).arg(done).arg(selected)));
        state.drawPage(layout.rightX+layout.rightW-168,layout.contentY,true);
    }
    state.iconButton(layout.previewSizeButton(true,false),UI::IconType::Minus,96);
    state.iconButton(layout.previewSizeButton(true,true),UI::IconType::Plus,97);
    p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(24,32,47));
    p.drawRoundedRect(QRectF(layout.rightX,layout.toolbarY()-2,layout.rightW,28),4,4);
    if(node.isSequenceMode()) {
        for(bool end:{false,true}) {
            const auto rect=layout.rangeField(end);
            p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(15,21,32));p.drawRoundedRect(rect,3,3);
            p.setFont(makeNodeFont(8.f));p.setPen(ice);
            p.drawText(rect,Qt::AlignCenter,QString::number(end?node.getEditorRangeEnd():node.getEditorRangeStart()));
            button(layout.rangeArrow(end,false),UI::IconType::ChevronLeft,end?92:90);
            button(layout.rangeArrow(end,true),UI::IconType::ChevronRight,end?93:91);
        }
        p.setPen(ice);p.drawText(QRectF(layout.rightX+86,layout.toolbarY(),12,24),Qt::AlignCenter,"-");
        const auto apply=layout.rangeApply();
        p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(node.getHoveredEditorControl()==69?QColor(40,67,81):QColor(27,45,58)));p.drawRoundedRect(apply,4,4);
        p.setPen(ice);p.drawText(apply,Qt::AlignCenter,QString::fromUtf8("✓"));
    }
    const UI::IconType icons[]={UI::IconType::Grid2x2,UI::IconType::WinClose,UI::IconType::ResetCanvasLoop,UI::IconType::VideoPlay,UI::IconType::Save,UI::IconType::ArchiveBox,UI::IconType::Document,UI::IconType::ReloadArrow,UI::IconType::ClearCacheBroom};
    for(int i=0;i<9;++i) {
        const auto rect=layout.toolbar(i); const int id=i==8?66:40+i;
        p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(node.getHoveredEditorControl()==id?QColor(40,57,75):QColor(27,39,55)));p.drawRoundedRect(rect,4,4);
        // Keep generous button padding with a compact 12px icon.
        const QRectF iconRect(rect.center()-QPointF(6,6),QSizeF(12,12));
        auto svg=UI::VectorIcons::getSvgTemplate(icons[i]);svg.replace("COLOR",ice.name());QSvgRenderer renderer(svg.toUtf8());renderer.render(&p,iconRect);
    }
}
}
