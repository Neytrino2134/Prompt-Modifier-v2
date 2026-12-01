#include "canvas/EditorSelection.h"
#include "app/Localization.h"
#include "app/ThemePalette.h"
#include "app/VectorIcons.h"
#include "canvas/ImageInputSources.h"
#include "ImageEditorPaintSupport.h"
namespace Rendering::Nodes {
void paintEditorInputPanel(const ImageEditorPaintContext &state) {
    auto &p = state.p;
    const auto &node = state.node;
    const auto &layout = state.layout;
    const float leftX = state.leftX;
    const float leftW = state.leftW;
    const float contentY = state.contentY;
    // ==========================================
    // LEFT PANE (INPUTS, BATCH, SEQUENCE, PROMPT)
    // ==========================================
    // 1. Input Images Section Header
    float inHdrY = contentY;
    float inHdrH = 26.0f;
    QRectF inHdrRect(leftX, inHdrY, leftW, inHdrH);
    p.setPen(Qt::NoPen);
    p.setBrush(UI::Theme::color(11, 19, 30)); // as dark as the input window below
    // (no bar behind the Input A / B buttons: the node background shows through)

    // Two switch buttons instead of the Input A / B menu; the page arrows and counter are gone.
    state.button(layout.bankButton(0), "Input A", 63, !Canvas::EditorCanvasPaging::sourceB(node));
    state.button(layout.bankButton(1), "Input B", 64, Canvas::EditorCanvasPaging::sourceB(node));
    {   // Provider switch (replaces the provider menu): Comfy / OpenAI / Google
        const bool comfy = node.getProperty("provider", "gemini") == "comfy-local";
        const bool openai = !comfy && Services::Models::provider(QString::fromStdString(node.getModel())) == "openai";
        state.button(layout.providerButton(0), "Comfy", 140, comfy);
        state.button(layout.providerButton(1), "OpenAI", 141, openai);
        state.button(layout.providerButton(2), "Google", 142, !comfy && !openai);
    }

    // Input header action icons [📄] [🔗] [🔄]
    float iconX = leftX + leftW - 20.0f;
    p.setFont(makeNodeFont(8.0f));
    p.setPen(UI::Theme::color(148, 163, 184));
    state.iconButton(layout.inputHeaderAction(0),UI::IconType::Plus,60);
    state.iconButton(layout.inputHeaderAction(1),UI::IconType::SettingsGear,61);
    state.iconButton(layout.inputHeaderAction(2),UI::IconType::Trash,62);
    state.iconButton(layout.inputHeaderAction(3),UI::IconType::LinkChain,88);
    state.iconButton(layout.inputHeaderAction(4),UI::IconType::ClipboardPaste,89);
    {
        int selectedInputs=int(Canvas::EditorCanvasPaging::selectedSources(node).size());
        if(Canvas::EditorCanvasPaging::sourceB(node)){selectedInputs=0;for(int i=0;i<Canvas::EditorCanvasPaging::inputCount(node);++i)if(node.isEditorInputChecked(i,true))++selectedInputs;}
        const UI::IconType icons[]={UI::IconType::Grid2x2,UI::IconType::WinClose,UI::IconType::ResetCanvasLoop};
        for(int i=0;i<3;++i)state.iconButton(layout.selectionButton(false,i),icons[i],80+i);
        p.setFont(makeNodeFont(8));p.setPen(UI::Theme::color(148,172,196));
        p.drawText(QRectF(leftX+8,contentY+32,leftW-160,26),Qt::AlignVCenter|Qt::AlignLeft,UI::I18n::text(QString("Selected: %1 / %2").arg(selectedInputs).arg(Canvas::EditorCanvasPaging::inputCount(node))));
    }
    state.iconButton(layout.previewSizeButton(false,false),UI::IconType::Minus,94);
    state.iconButton(layout.previewSizeButton(false,true),UI::IconType::Plus,95);

    // 2. Input Thumbnails Grid (4 columns x 3 rows = 12 slots)
    float inGridY = float(layout.inputCard(0).y()); { // darker input window, set apart from the node background (like the Input node panels)
        p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(11,19,30));p.drawRoundedRect(layout.inputViewport(),9,9);
        const auto divider=layout.divider();const bool hot=node.getHoveredEditorControl()==98;
        p.setPen(QPen(hot?UI::Theme::color(48,201,232):UI::Theme::color(46,71,91),hot?2:1));
        p.drawLine(QPointF(divider.left(),divider.center().y()),QPointF(divider.right(),divider.center().y()));
        p.setPen(QPen(hot?UI::Theme::color(161,237,248):UI::Theme::color(99,139,162),1.5));
        for(int offset:{-3,0,3})p.drawLine(QPointF(divider.center().x()-13,divider.center().y()+offset),QPointF(divider.center().x()+13,divider.center().y()+offset));
    }
    const bool addHover=node.getProperty("input_area_hover","0")=="1"||node.getProperty("image_drop_hover","0")=="1";
    int inCols = layout.galleryColumns(false);
    int inRows = layout.galleryRows(false);
    float slotGap = layout.galleryGap();
    float slotW = float(layout.inputCard(0).width());
    float slotH = float(layout.inputCard(0).height());

    const auto &inImgs = Canvas::EditorCanvasPaging::inputs(node);
    const auto fallback = Canvas::EditorCanvasPaging::fallback(node);
    int totalImages = 0;
    if (!inImgs.empty()) {
        totalImages = static_cast<int>(inImgs.size());
    } else if (!fallback.empty() && QFile::exists(QString::fromStdString(fallback))) {
        totalImages = 1;
    }

    auto paintAddCard=[&](const QRectF& rect){
        const auto center=rect.center();
        const qreal half=std::min(10.,rect.width()*.12);
        p.save();p.setPen(QPen(UI::Theme::primary(),2.6,Qt::SolidLine,Qt::RoundCap));
        p.drawLine(center-QPointF(half,0),center+QPointF(half,0));
        p.drawLine(center-QPointF(0,half),center+QPointF(0,half));
        p.restore();
    };
    if (totalImages == 0) {
        float sx = float(layout.inputCard(0).x());
        float sy = inGridY;
        QRectF slotRect(sx, sy, slotW, slotH);

        p.setPen(QPen(addHover?UI::Theme::primary():UI::Theme::color(51,65,85,140),addHover?1.8:1.,Qt::DashLine));
        p.setBrush(UI::Theme::color(15, 23, 42, 100));
        p.drawRoundedRect(slotRect, 4.0, 4.0);

        paintAddCard(slotRect);
    } else {
        // Scrolling advances one row in the responsive grid.
        for (int r = 0; r < inRows; ++r) {
            for (int c = 0; c < inCols; ++c) {
                int localCell = r * inCols + c;
                int slotIdx = Canvas::EditorCanvasPaging::index(node, false, localCell);
                if (slotIdx > totalImages || slotIdx >= Canvas::EditorCanvasPaging::limit)
                    continue;

                float sx = float(layout.inputCard(0).x()) + c * (slotW + slotGap);
                float sy = inGridY + r * (slotH + slotGap);
                QRectF slotRect(sx, sy, slotW, slotH);

                if (slotIdx == totalImages) {
                    p.setPen(QPen(addHover?UI::Theme::primary():UI::Theme::color(51,65,85,140),addHover?1.8:1.,Qt::DashLine));
                    p.setBrush(UI::Theme::color(15, 23, 42, 100));
                    p.drawRoundedRect(slotRect, 4.0, 4.0);

                    paintAddCard(slotRect);
                    continue;
                }

                bool isChecked =
                    node.isEditorInputChecked(slotIdx, Canvas::EditorCanvasPaging::sourceB(node));
                bool hasImg = (slotIdx < static_cast<int>(inImgs.size()) && !inImgs[slotIdx].empty() &&
                               QFile::exists(QString::fromStdString(inImgs[slotIdx])));
                std::string sPath;
                if (hasImg) {
                    sPath = inImgs[slotIdx];
                } else if (slotIdx == 0 && !fallback.empty() &&
                           QFile::exists(QString::fromStdString(fallback))) {
                    sPath = fallback;
                    hasImg = true;
                }

                const bool focused=hasImg&&Canvas::EditorSelection::highlighted(node,Canvas::EditorSelection::inputWindow(node),slotIdx);
                p.setPen(QPen(focused ? UI::Theme::color(56, 189, 248) : hasImg ? UI::Theme::color(51, 65, 85) : UI::Theme::color(51, 65, 85, 120), focused ? 1.8 : 1.0, hasImg ? Qt::SolidLine : Qt::DashLine));
                p.setBrush(UI::Theme::color(15, 23, 42));
                p.drawRoundedRect(slotRect, 4.0, 4.0);

                if (hasImg) {
                    QImage simg = Services::PreviewImageCache::instance().getAsync(QString::fromStdString(sPath), 256, node.getId());
                    if (!simg.isNull()) {
                        p.save();
                        QPainterPath sc;
                        sc.addRoundedRect(slotRect.adjusted(1, 1, -1, -1), 3.0, 3.0);
                        p.setClipPath(sc);
                        QSizeF scaled =
                            QSizeF(simg.size()).scaled(slotRect.adjusted(3,3,-3,-3).size(), Qt::KeepAspectRatio);
                        QRectF str(slotRect.x() + (slotRect.width() - scaled.width()) * 0.5f,
                                   slotRect.y() + (slotRect.height() - scaled.height()) * 0.5f,
                                   scaled.width(), scaled.height());
                        p.drawImage(str, simg);
                        p.restore();
                    }
                    const bool b=Canvas::EditorCanvasPaging::sourceB(node);
                    if(Canvas::ImageInputSources::linked(node,slotIdx,b)){
                        const auto rect=layout.inputClose(r*inCols+c);
                        p.setPen(Qt::NoPen);p.setBrush(UI::Theme::color(18,29,43));p.drawRoundedRect(rect,3,3);
                        auto svg=UI::VectorIcons::getSvgTemplate(UI::IconType::LinkChain);svg.replace("COLOR",UI::Theme::primary().name());
                        QSvgRenderer renderer(svg.toUtf8());renderer.render(&p,rect.adjusted(2,2,-2,-2));
                    }else if(node.getHoveredEditorControl()==1000+r*inCols+c){ // close shows only while the cursor is on the card
                        const auto rect=layout.inputClose(r*inCols+c);
                        const bool hover=node.getProperty("image_close_hover","-1")==std::to_string(slotIdx);
                        const QColor red(239,68,68);
                        p.setPen(Qt::NoPen);
                        p.setBrush(hover?QColor(153,27,27):UI::Theme::color(18,29,43));
                        p.drawRoundedRect(rect,3,3);
                        auto svg=UI::VectorIcons::getSvgTemplate(UI::IconType::WinClose);
                        svg.replace("COLOR",hover?QString("#ffffff"):UI::Theme::primary().name());
                        QSvgRenderer renderer(svg.toUtf8());renderer.render(&p,rect.adjusted(3,3,-3,-3));
                    }
                } else {
                    p.setFont(makeNodeFont(7.0f));
                    p.setPen(UI::Theme::color(100, 116, 139));
                    p.drawText(slotRect, Qt::AlignCenter, UI::I18n::text("Drop/Click"));
                }

                // Checkbox top-left
                QRectF chkBox(sx + 3.0f, sy + 3.0f, 12.0f, 12.0f);
                p.setPen(QPen(UI::Theme::color(71, 85, 105), 1.0));
                p.setBrush(isChecked ? UI::Theme::color(2, 132, 199) : UI::Theme::color(15, 23, 42, 200));
                p.drawRoundedRect(chkBox, 2.0, 2.0);
                if (isChecked) {
                    p.setPen(QPen(Qt::white, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    p.drawLine(QPointF(chkBox.left() + 2.5, chkBox.top() + 6.0),
                               QPointF(chkBox.left() + 5.0, chkBox.top() + 9.0));
                    p.drawLine(QPointF(chkBox.left() + 5.0, chkBox.top() + 9.0),
                               QPointF(chkBox.left() + 9.5, chkBox.top() + 3.0));
                }

                // Slot label bottom-left
                p.setFont(makeNodeFont(6.5f, QFont::Bold));
                p.setPen(UI::Theme::color(241, 245, 249));
                p.drawText(QRectF(sx + 4.0f, sy + slotH - 14.0f, 24.0f, 12.0f),
                           Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text(QString("#%1").arg(slotIdx + 1)));
            }
        }
    }

    state.toggle(layout.batch(), "Batch API Mode",
                 node.isBatchApiMode() ? "Delayed processing · −50% cost" : "Immediate generation", 30,
                 node.isBatchApiMode());
    const float seqBoxY = layout.sequenceY, seqBoxH = layout.sequenceH;
    state.panel(layout.sequence());
    state.toggle(QRectF(leftX, seqBoxY, leftW, 56), "Sequence Mode",
                 node.isSequenceMode() ? "Configure frame processing" : "Process input images frame by frame",
                 31, node.isSequenceMode());
    for (int id : {33,32}) {
        const bool value=id==33?node.isSequentialPromptMode():node.isSequentialCombinationMode();
        state.button(layout.control(id), (value?QString("✓  "):QString("○  "))+
                     (id==33?"Sequential prompts":"Combine frames"),id,
                     value&&node.isSequenceMode(),node.isSequenceMode());
    }
    state.scrollBar(false);
    // 5. Prompt Library Bar & Text Box
    auto promptBtn = [&](QRectF rect, int id) {
        p.setPen(Qt::NoPen);
        p.setBrush(node.getHoveredEditorControl() == id ? UI::Theme::color(29, 77, 101) : UI::Theme::color(24, 36, 52));
        p.drawRoundedRect(rect, 8.0, 8.0);
    };

    // (A) Prompt Library dropdown button
    promptBtn(layout.promptLibrary(), 50);
    p.setFont(makeNodeFont(10.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(222, 238, 255));
    p.drawText(layout.promptLibrary().adjusted(12, 0, -20, 0), Qt::AlignLeft | Qt::AlignVCenter, UI::I18n::text("Prompt Library"));
    p.setFont(makeNodeFont(9.0f, QFont::DemiBold));
    p.setPen(UI::Theme::color(102, 215, 250));
    p.drawText(layout.promptLibrary().adjusted(0, 0, -10, 0), Qt::AlignRight | Qt::AlignVCenter, UI::I18n::text("▾"));

    const auto winRect=layout.promptLibraryWindow();promptBtn(winRect,51);
    drawPromptToolbarIcon(p,winRect,PromptToolbarIcon::Library);
    const PromptToolbarIcon actions[]={PromptToolbarIcon::Add,PromptToolbarIcon::Refresh,PromptToolbarIcon::Microphone};
    for(int i=0;i<3;++i) {const auto rect=layout.promptAction(i);promptBtn(rect,52+i);drawPromptToolbarIcon(p,rect,actions[i]);}
    promptBtn(layout.promptClearText(),55);
    drawPromptToolbarIcon(p,layout.promptClearText(),PromptToolbarIcon::Trash);
    renderNodeTextField(p, node, "content", state.context.textController);
}
} // namespace Rendering::Nodes


