#include "app/ShortcutRegistry.h"
#include "CaptureOverlayWidget.h"
#include "CaptureHubPlacement.h"
#include <QScreen>
#include <QWindow>
#include <QHideEvent>
#include "ScreenCaptureEngine.h"
#include "../../app/UiDesign.h"
#include "../../app/ColorPresetMenu.h"
#include <functional>
#include <QGridLayout>
#include <QSettings>
#include "../../canvas/ImageInputSliceGeometry.h"
#include <QTimer>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include <QPainter>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QApplication>
#include <QClipboard>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMenu>
#include <QActionGroup>
#include <QVariantAnimation>
#include <QGraphicsOpacityEffect>
#include <QAbstractItemView>
#include <QButtonGroup>
#include <QShortcut>
#include <QToolTip>
#include <QPlainTextEdit>
#include <QFontMetricsF>
#include <QLabel>
#include <QRegularExpression>
#include <QGraphicsDropShadowEffect>
#include <cmath>
#include <algorithm>
namespace QuickCanvas {
namespace {
QString textEditorStyle(const QColor& color) {
    return QString("QPlainTextEdit {background:rgba(17,28,43,120);color:%1;border:1px solid rgba(31,78,121,220);border-radius:5px;padding:3px;}").arg(color.name());
}
// Colour button: a square with the current colour inside.
QIcon colorIcon(const QColor& color) {
    QPixmap image(24,24); image.fill(Qt::transparent); QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#d6e5f5"),1.8));p.setBrush(Qt::NoBrush);p.drawRoundedRect(QRectF(3,3,18,18),3,3);
    p.setPen(Qt::NoPen);p.setBrush(color);p.drawRoundedRect(QRectF(7,7,10,10),2,2);
    return QIcon(image);
}
QIcon toolIcon(int type);
// Frame around the text editor: drag the title bar to move it, drag the edges to resize it.
class TextFrame final : public QFrame {
public:
    // sizeMenu / colorMenu are the toolbar menus: choosing there or in the title bar is the same action.
    TextFrame(QWidget* parent,QMenu* sizeMenu,std::function<void(QPushButton*)> chooseColor) : QFrame(parent) {
        setMouseTracking(true);setAttribute(Qt::WA_StyledBackground,false);
        setContentsMargins(0,0,0,0);
        const QString style="QPushButton {background:#17314a;color:#dce8f5;border:0;border-radius:4px;padding:0 6px;font-size:11px;font-weight:600;}"
                            "QPushButton:hover {background:#007dbd;} QPushButton::menu-indicator {image:none;width:0;}";
        m_sizeButton=new QPushButton(this);m_sizeButton->setFixedSize(56,18);m_sizeButton->setStyleSheet(style);
        m_sizeButton->setCursor(Qt::PointingHandCursor);m_sizeButton->setFocusPolicy(Qt::NoFocus);m_sizeButton->setToolTip("Размер шрифта");m_sizeButton->setMenu(sizeMenu);
        m_colorButton=new QPushButton(this);m_colorButton->setFixedSize(26,18);m_colorButton->setStyleSheet(style+"QPushButton {padding:0;}");
        m_colorButton->setIconSize({14,14});m_colorButton->setCursor(Qt::PointingHandCursor);m_colorButton->setFocusPolicy(Qt::NoFocus);m_colorButton->setToolTip("Цвет текста");connect(m_colorButton,&QPushButton::clicked,this,[this,chooseColor]{chooseColor(m_colorButton);});
        // Help: an inert "?" whose tooltip carries the hints that used to sit inside the field.
        m_helpButton=new QPushButton("?",this);m_helpButton->setFixedSize(22,18);m_helpButton->setFocusPolicy(Qt::NoFocus);m_helpButton->setCursor(Qt::PointingHandCursor);
        m_helpButton->setStyleSheet("QPushButton {background:#17314a;color:#dce8f5;border:0;border-radius:4px;padding:0;font-size:12px;font-weight:700;} QPushButton:hover {background:#17314a;}");
        m_helpButton->setToolTip("Enter — добавить\nShift+Enter — новая строка\nEsc — отмена");
        m_closeButton=new QPushButton(this);m_closeButton->setFixedSize(22,18);m_closeButton->setFocusPolicy(Qt::NoFocus);m_closeButton->setCursor(Qt::PointingHandCursor);
        m_closeButton->setToolTip("Закрыть — отмена (Esc)");m_closeButton->setIcon(toolIcon(11));m_closeButton->setIconSize({10,10});
        m_closeButton->setStyleSheet(style+"QPushButton {padding:0;} QPushButton:hover {background:#b4232f;}");
        connect(m_closeButton,&QPushButton::clicked,this,[this]{if(onClose)onClose();});
    }
    std::function<void()> onClose;
    // The smallest frame still shows every element of the title bar.
    static int minimumWidth(){return Margin*2+8+34+56+26+22+22+4*5;}
    void sync(int textSize,const QColor& color){m_sizeButton->setText(QString::number(textSize)+" px");m_colorButton->setIcon(colorIcon(color));}
    void setLimit(const QRect& limit){m_limit=limit;}
    static constexpr int Margin=5,Header=22,Edge=6;
    static QMargins margins(){return {Margin,Margin+Header+3,Margin,Margin};}
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        const QRectF body=QRectF(rect()).adjusted(.5,.5,-.5,-.5);
        p.setPen(QPen(QColor(31,78,121,235),1.4));p.setBrush(Qt::NoBrush);p.drawRoundedRect(body,6,6);
        p.setPen(Qt::NoPen);p.setBrush(QColor(19,48,74,170));p.drawRoundedRect(headerRect(),4,4);
        p.setPen(QColor("#dce8f5"));QFont font=p.font();font.setPixelSize(11);font.setBold(true);p.setFont(font);
        p.drawText(headerRect().adjusted(8,0,-m_sizeButton->width()-m_colorButton->width()-m_helpButton->width()-m_closeButton->width()-20,0),Qt::AlignVCenter|Qt::AlignLeft,"Текст");
    }
    void resizeEvent(QResizeEvent* e) override {
        QFrame::resizeEvent(e);
        const QRect header=headerRect();
        m_closeButton->move(header.right()-m_closeButton->width()-4,header.top()+(header.height()-m_closeButton->height())/2);
        m_helpButton->move(m_closeButton->x()-m_helpButton->width()-4,m_closeButton->y());
        m_colorButton->move(m_helpButton->x()-m_colorButton->width()-4,m_closeButton->y());
        m_sizeButton->move(m_colorButton->x()-m_sizeButton->width()-4,m_colorButton->y());
    }
    void mousePressEvent(QMouseEvent* e) override {
        if(e->button()!=Qt::LeftButton){e->ignore();return;}
        m_edges=edgesAt(e->pos());m_moving=!m_edges&&headerRect().contains(e->pos());
        m_press=e->globalPosition().toPoint();m_start=geometry();e->accept();
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if(!(e->buttons()&Qt::LeftButton)||(!m_edges&&!m_moving)){updateCursor(e->pos());return;}
        const QPoint delta=e->globalPosition().toPoint()-m_press;QRect r=m_start;
        if(m_moving){
            r.translate(delta);
            if(m_limit.isValid()){r.moveLeft(std::clamp(r.left(),m_limit.left(),std::max(m_limit.left(),m_limit.right()+1-r.width())));r.moveTop(std::clamp(r.top(),m_limit.top(),std::max(m_limit.top(),m_limit.bottom()+1-r.height())));}
        }else{
            const QSize minimum(minimumWidth(),Margin*2+Header+3+44);
            if(m_edges&1)r.setLeft(std::min(m_start.left()+delta.x(),m_start.right()+1-minimum.width()));
            if(m_edges&2)r.setRight(std::max(m_start.right()+delta.x(),m_start.left()+minimum.width()-1));
            if(m_edges&4)r.setTop(std::min(m_start.top()+delta.y(),m_start.bottom()+1-minimum.height()));
            if(m_edges&8)r.setBottom(std::max(m_start.bottom()+delta.y(),m_start.top()+minimum.height()-1));
            if(m_limit.isValid())r=r.intersected(m_limit);
        }
        setGeometry(r);
    }
    void mouseReleaseEvent(QMouseEvent* e) override {m_edges=0;m_moving=false;updateCursor(e->pos());e->accept();}
private:
    QRect headerRect() const {return QRect(Margin,Margin,width()-Margin*2,Header);}
    int edgesAt(const QPoint& p) const {
        int edges=0;if(p.x()<=Edge)edges|=1;if(p.x()>=width()-1-Edge)edges|=2;if(p.y()<=Edge)edges|=4;if(p.y()>=height()-1-Edge)edges|=8;return edges;
    }
    void updateCursor(const QPoint& p){
        const int edges=edgesAt(p);
        setCursor(edges==1||edges==2?Qt::SizeHorCursor:edges==4||edges==8?Qt::SizeVerCursor:edges==5||edges==10?Qt::SizeFDiagCursor:edges?Qt::SizeBDiagCursor:headerRect().contains(p)?Qt::SizeAllCursor:Qt::ArrowCursor);
    }
    QRect m_limit,m_start;QPoint m_press;int m_edges{};bool m_moving{};QPushButton *m_sizeButton{},*m_colorButton{},*m_helpButton{},*m_closeButton{};
};
QIcon toolIcon(int type) {
    QPixmap image(24,24); image.fill(Qt::transparent); QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(QColor("#d6e5f5"),1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    if(type==0) {p.drawLine(4,12,20,12);p.drawLine(12,4,12,20);p.drawPolyline(QPolygonF{{7,9},{4,12},{7,15}});p.drawPolyline(QPolygonF{{17,9},{20,12},{17,15}});}
    if(type==1)p.drawRoundedRect(QRectF(4,5,16,14),2,2);
    if(type==2){p.drawLine(4,19,20,5);p.drawPolyline(QPolygonF{{12,5},{20,5},{20,13}});}
    if(type==3)p.drawLine(4,19,20,5);
    if(type==4){p.drawPolyline(QPolygonF{{4,19},{5,14},{16,3},{21,8},{10,19},{4,19}});p.drawLine(14,5,19,10);}
    if(type==5){QFont f("Segoe UI");f.setBold(true);f.setPixelSize(20);p.setFont(f);p.drawText(QRectF(0,0,24,24),Qt::AlignCenter,"T");}
    if(type==6||type==7){const bool right=type==7;p.translate(right?24:0,0);p.scale(right?-1:1,1);p.drawPolyline(QPolygonF{{9,4},{4,9},{9,14}});QPainterPath arc;arc.moveTo(4,9);arc.lineTo(14,9);arc.cubicTo(23,9,23,21,13,21);p.drawPath(arc);}
    if(type==8){p.drawRoundedRect(QRectF(8,8,12,12),1.5,1.5);p.drawPolyline(QPolygonF{{16,5},{16,3},{3,3},{3,16},{5,16}});}
    if(type==9){p.drawRoundedRect(QRectF(5,5,14,16),2,2);p.fillRect(QRectF(9,3,6,4),QColor("#142438"));p.drawRoundedRect(QRectF(9,3,6,4),1,1);p.drawLine(8,12,16,12);p.drawLine(12,8,12,16);}
    if(type==10){p.drawRoundedRect(QRectF(3,3,18,18),2,2);p.drawLine(7,7,16,16);p.drawPolyline(QPolygonF{{10,16},{16,16},{16,10}});}
    if(type==11){p.drawLine(5,5,19,19);p.drawLine(19,5,5,19);}
    if(type==12){p.drawRoundedRect(QRectF(3,3,18,18),2,2);p.drawLine(3,8,21,8);p.drawLine(8,8,8,21);p.drawLine(11,12,18,12);p.drawLine(11,16,18,16);}
    if(type==22){ // N-gon: closed polygon with vertex dots
        const QPolygonF poly{{12,3},{20,8},{18,18},{9,21},{4,12}};p.drawPolygon(poly);p.setBrush(QColor("#d6e5f5"));for(const auto& point:poly)p.drawEllipse(point,1.6,1.6);
    }
    if(type==23){p.setBrush(QColor("#d6e5f5"));for(int column:{0,1})for(int row:{0,1,2})p.drawRoundedRect(QRectF(4+column*9,4+row*6.5,7,4.5),1,1);}
    if(type==21){p.drawRoundedRect(QRectF(4,3,16,11),1.5,1.5);p.drawLine(4,19,20,19);p.drawLine(4,17,4,21);p.drawLine(20,17,20,21);}
    if(type==19){p.setBrush(QColor("#d6e5f5"));p.drawRoundedRect(QRectF(4,5,16,14),2,2);}
    if(type==20){ // eyedropper: bulb, collar, tube and tip, tilted 45°
        p.translate(12,12);p.rotate(45);p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(-3,-11,6,5),2,2);p.drawLine(QPointF(-5.5,-6),QPointF(5.5,-6));
        p.drawRect(QRectF(-2.5,-6,5,9));p.drawLine(QPointF(0,3),QPointF(0,9));
    }
    if(type==13){p.setPen(QPen(QColor("#00d2ff"),2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.drawPolyline(QPolygonF{{4,12},{10,18},{20,6}});}
    if(type==14){p.setPen(QPen(QColor("#ff5a50"),2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.drawEllipse(QRectF(3,3,18,18));p.drawLine(12,7,12,13);p.drawPoint(12,17);}
    if(type==15){p.drawEllipse(QRectF(4,4,16,16));p.setBrush(QColor("#00d2ff"));p.drawEllipse(QRectF(7,7,4,4));p.setBrush(QColor("#ff5a50"));p.drawEllipse(QRectF(13,7,4,4));p.setBrush(QColor("#ffd43b"));p.drawEllipse(QRectF(10,13,4,4));}
    if(type==16){for(int i=0;i<3;++i){p.setPen(QPen(QColor("#d6e5f5"),1+i*1.5,Qt::SolidLine,Qt::RoundCap));p.drawLine(5,6+i*6,19,6+i*6);}}
    if(type==18){for(int sx:{0,1})for(int sy:{0,1}){const int x=sx?20:4,y=sy?20:4;p.drawPolyline(QPolygonF{{double(x),double(sy?y-5:y+5)},{double(x),double(y)},{double(sx?x-5:x+5),double(y)}});}p.drawLine(9,9,15,9);p.drawLine(12,9,12,16);}
    if(type==24){p.drawRoundedRect(QRectF(4,4,16,16),2,2);p.drawRect(QRectF(8,4,8,5));p.drawRect(QRectF(8,13,8,7));}
    if(type==25){p.drawEllipse(QRectF(8,8,8,8));for(int i=0;i<8;++i){p.save();p.translate(12,12);p.rotate(i*45);p.drawLine(QPointF(0,-7),QPointF(0,-10));p.restore();}}
    if(type==17){QFont f("Segoe UI");f.setBold(true);f.setPixelSize(18);p.setFont(f);p.drawText(QRectF(0,2,16,20),Qt::AlignCenter,"A");p.drawLine(20,5,20,19);p.drawPolyline(QPolygonF{{17,8},{20,5},{23,8}});p.drawPolyline(QPolygonF{{17,16},{20,19},{23,16}});}
    return QIcon(image);
}
}
CaptureOverlayWidget::CaptureOverlayWidget(QWidget* parent)
    : QWidget(parent,Qt::Window|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint|Qt::Tool) {
    setAttribute(Qt::WA_QuitOnClose,false);setAttribute(Qt::WA_OpaquePaintEvent); setMouseTracking(true);setFocusPolicy(Qt::StrongFocus);
    m_toolbar=new QWidget(this);m_toolbar->setObjectName("captureToolbar");m_toolbar->setProperty("tooltipPlacement","Top");
    m_drawingToolbar=new QWidget(this);m_drawingToolbar->setObjectName("captureDrawingToolbar");m_drawingToolbar->setProperty("tooltipPlacement","Top");
    const auto panelStyle=UI::Design::buttons()+QStringLiteral(
        "QWidget#captureToolbar,QWidget#captureDrawingToolbar {background:#111c2b;border:1px solid #354b64;border-radius:9px;}"
        "QPushButton {padding:0 6px;font-size:12px;border:0;border-radius:5px;}"
        "QPushButton:hover,QPushButton:checked {background:#007dbd;border:0;}"
        "QComboBox {background:#142438;color:#dce8f5;border:0;border-radius:5px;padding:2px 5px;font-size:12px;}"
        "QComboBox:hover {background:#007dbd;}"
        "QComboBox QAbstractItemView {background:#142438;color:#dce8f5;selection-background-color:#007dbd;border:0;}");
    m_toolbar->setStyleSheet(panelStyle);m_drawingToolbar->setStyleSheet(panelStyle);
    auto* layout=new QVBoxLayout(m_toolbar);layout->setContentsMargins(5,5,5,5);layout->setSpacing(3);
    auto* tools=new QGridLayout(m_drawingToolbar);m_toolGrid=tools;tools->setContentsMargins(5,5,5,5);tools->setSpacing(3); auto* group=new QButtonGroup(this);group->setExclusive(true);
    const QStringList tips={"Переместить рамку (V)","Прямоугольник (R)","Стрелка (A)","Линия (L)","Карандаш (P)","Текст (T) — протяните область по снимку","Залитый прямоугольник (F)","Пипетка (I) — кликните, чтобы взять цвет с экрана","Размер (S) — прямоугольник с подписью размера в px","N-gon Crop (N) — расставьте точки, замкните клик по первой точке или двойным кликом; края заливаются соседними пикселями"};
    const int toolIcons[kToolCount]={0,1,2,3,4,5,19,20,21,22};
    m_tools.resize(kToolCount);
    // Visual order: the filled rectangle sits right after the outlined one, the eyedropper at the end.
    for(int i:{0,1,6,8,2,3,4,5,9,7}){auto* b=new QPushButton(m_drawingToolbar);b->setIcon(toolIcon(toolIcons[i]));b->setIconSize({14,14});b->setFixedSize(28,28);b->setFocusPolicy(Qt::NoFocus);b->setCheckable(true);b->setObjectName("captureTool"+QString::number(i));b->setToolTip(tips[i]);b->setCursor(Qt::PointingHandCursor);group->addButton(b);m_toolWidgets.append(b);m_tools[i]=b;connect(b,&QPushButton::clicked,this,[this,i]{setTool(static_cast<Tool>(i));});}
    auto option=[&](const char* name,int icon,const QString& tip){auto* button=new QPushButton(m_drawingToolbar);button->setObjectName(name);button->setFixedSize(28,28);button->setIcon(toolIcon(icon));button->setIconSize({14,14});button->setToolTip(tip);button->setFocusPolicy(Qt::NoFocus);button->setCursor(Qt::PointingHandCursor);button->setStyleSheet("QPushButton {padding:0;} QPushButton::menu-indicator {image:none;width:0;height:0;}");button->setMenu(new QMenu(button));m_toolWidgets.append(button);return button;};
    m_colorButton=option("captureColor",15,"Цвет: "+m_color.name());m_colorButton->setIcon(colorIcon(m_color));
    // The same swatch + HEX popup as the note node's colour menu.
    if(auto* unused=m_colorButton->menu()){m_colorButton->setMenu(nullptr);delete unused;}
    connect(m_colorButton,&QPushButton::clicked,this,[this]{chooseColor(m_colorButton);});
    m_strokeButton=option("captureStrokeWidth",16,"Толщина линии: 3 px");auto* widths=new QActionGroup(this);widths->setExclusive(true);
    for(int value:{2,3,5,8}){auto* action=m_strokeButton->menu()->addAction(QString::number(value)+" px");action->setCheckable(true);action->setData(value);widths->addAction(action);action->setChecked(value==3);connect(action,&QAction::triggered,this,[this,value]{m_width=value;m_strokeButton->setToolTip(QString("Толщина линии: %1 px").arg(value));});}
    m_textSizeButton=option("captureTextSize",17,"Размер текста: 24 px — доступен для инструмента Текст");auto* sizes=new QActionGroup(this);sizes->setExclusive(true);
    for(int value:{14,18,24,32,48}){auto* action=m_textSizeButton->menu()->addAction(QString::number(value)+" px");action->setCheckable(true);action->setData(value);sizes->addAction(action);action->setChecked(value==24);connect(action,&QAction::triggered,this,[this,value]{m_textSize=value;if(m_textFrame)static_cast<TextFrame*>(m_textFrame)->sync(m_textSize,m_color);m_textSizeButton->setToolTip(QString("Размер текста: %1 px").arg(value));if(m_textEditor){auto font=m_textEditor->font();font.setPixelSize(value);m_textEditor->setFont(font);}});}
    m_undoButton=new QPushButton(m_drawingToolbar);m_redoButton=new QPushButton(m_drawingToolbar);
    int index=6;for(auto* b:{m_undoButton,m_redoButton}){b->setIcon(toolIcon(index++));b->setIconSize({14,14});b->setFixedSize(28,28);b->setFocusPolicy(Qt::NoFocus);b->setCursor(Qt::PointingHandCursor);m_toolWidgets.append(b);}
    // Toggle: the tool panel in one column or two (remembered between captures).
    // When on, only the icon lights up (accent tint) instead of the button background.
    QIcon columnsIcon=toolIcon(23);{QPixmap lit=columnsIcon.pixmap(24,24);QPainter tint(&lit);tint.setCompositionMode(QPainter::CompositionMode_SourceIn);tint.fillRect(lit.rect(),QColor("#2fb8ff"));tint.end();columnsIcon.addPixmap(lit,QIcon::Normal,QIcon::On);}
    m_columnsButton=new QPushButton(m_drawingToolbar);m_columnsButton->setObjectName("captureColumns");m_columnsButton->setFixedSize(28,28);m_columnsButton->setIcon(columnsIcon);m_columnsButton->setIconSize({14,14});
    m_columnsButton->setStyleSheet("QPushButton#captureColumns:checked {background:transparent;} QPushButton#captureColumns:checked:hover {background:#1c3550;}");
    m_columnsButton->setCheckable(true);m_columnsButton->setFocusPolicy(Qt::NoFocus);m_columnsButton->setCursor(Qt::PointingHandCursor);m_columnsButton->setToolTip("Панель инструментов в два столбца");
    m_twoColumns=QSettings("PromptModifier2","PromptModifierApp").value("capture/two_columns",false).toBool();m_columnsButton->setChecked(m_twoColumns);
    connect(m_columnsButton,&QPushButton::toggled,this,[this](bool on){m_twoColumns=on;QSettings("PromptModifier2","PromptModifierApp").setValue("capture/two_columns",on);arrangeTools();placeToolbar();});
    m_toolWidgets.prepend(m_columnsButton);arrangeTools();
    m_undoButton->setObjectName("captureUndo");m_redoButton->setObjectName("captureRedo");m_undoButton->setToolTip("Отменить (Ctrl+Z)");m_redoButton->setToolTip("Повторить (Ctrl+Y)");
    connect(m_undoButton,&QPushButton::clicked,this,&CaptureOverlayWidget::undo);connect(m_redoButton,&QPushButton::clicked,this,&CaptureOverlayWidget::redo);
    auto* actions=new QHBoxLayout;
    auto add=[&](int icon,const QString& tip,const QString& name,auto callback){
        auto* button=new QPushButton(m_toolbar);button->setObjectName(name);button->setIcon(toolIcon(icon));button->setIconSize({14,14});button->setFixedSize(28,28);
        button->setToolTip(tip);button->setAccessibleName(tip.section('\n',0,0));button->setProperty("designIconOnly",true);button->setFocusPolicy(Qt::NoFocus);button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet("QPushButton {padding:0;border:0;border-radius:5px;background:#142438;} QPushButton:hover {background:#007dbd;} QPushButton:pressed {background:#006da5;}");
        actions->addWidget(button);connect(button,&QPushButton::clicked,this,callback);return button;
    };
    // Left to right: settings, Clipboard HUB | Image to text, Clipboard history, canvas, save to file, copy, close.
    m_settingsButton=add(25,"Настройки скриншотов","captureSettings",[this]{emit settingsRequested();});
    m_settingsButton->hide();
    m_hubButton=add(12,"Показать / скрыть мини Clipboard HUB","captureClipboardHub",[this]{
        finishText(true);
        if(m_hubOpen){detachClipboardHub();return;}
        // Only mark the toggle active once the host actually attaches the HUB.
        m_hubButton->setChecked(false);
        emit clipboardHubRequested();
    });
    m_hubButton->setCheckable(true);
    m_hubButton->setStyleSheet(m_hubButton->styleSheet()+" QPushButton:checked {background:#007dbd;}");
    {auto* divider=new QFrame(m_toolbar);divider->setFrameShape(QFrame::VLine);divider->setFixedSize(2,22);divider->setStyleSheet("QFrame {color:#354b64;background:#354b64;border:0;}");actions->addWidget(divider);}
    m_textButton=add(18,"Image → текст\nРаспознать текст на снимке и скопировать его в буфер обмена","captureImageToText",[this]{
        finishText(true);const auto image=resultImage();if(image.isNull())return;
        dismiss(true);emit imageToTextRequested(image);
    });
    m_textButton->hide();
    m_historyButton=add(9,"В Clipboard\nСохранить снимок в историю, продолжить редактирование","captureHistory",[this]{finishText(true);const auto image=resultImage();if(!image.isNull())emit clipboardHistoryRequested(image);});
    add(10,"На холст (Enter)","captureSend",[this]{complete(false);});
    m_saveButton=add(24,"Сохранить\nСохранить выделенную область в папку скриншотов","captureSave",[this]{
        finishText(true);const auto image=resultImage();if(image.isNull())return;
        dismiss(true);emit regionSaved(image);
    });
    m_saveButton->hide();
    add(8,"Копировать (Ctrl+C)","captureCopy",[this]{complete(true);});
    add(11,"Отмена (Esc)","captureCancel",[this]{cancelCapture();});
    auto shortcut=[&](QString id,QString title,QList<QKeySequence> defaults,auto callback){auto& registry=UI::ShortcutRegistry::instance();registry.add(id,"Скриншот",title,defaults,this,callback);auto* key=new QShortcut(this);key->setKeys(registry.command(id)->keys);key->setContext(Qt::WidgetWithChildrenShortcut);connect(key,&QShortcut::activated,this,callback);connect(&registry,&UI::ShortcutRegistry::changed,key,[key,id]{key->setKeys(UI::ShortcutRegistry::instance().command(id)->keys);});m_shortcuts.append(key);};
    shortcut("capture.undo","Отменить",{QKeySequence::Undo},[this]{undo();});shortcut("capture.redo","Повторить",{QKeySequence("Ctrl+Y"),QKeySequence("Ctrl+Shift+Z")},[this]{redo();});
    shortcut("capture.copy","Копировать снимок",{QKeySequence::Copy},[this]{complete(true);});shortcut("capture.canvas","На холст",{QKeySequence(Qt::Key_Return),QKeySequence(Qt::Key_Enter)},[this]{complete(false);});
    shortcut("capture.cancel","Отмена",{QKeySequence(Qt::Key_Escape)},[this]{cancelCapture();});
    const QStringList toolKeys={"V","R","A","L","P","T","F","I","S","N"};for(int i=0;i<kToolCount;++i){const QString id="capture.tool"+QString::number(i);shortcut(id,tips[i],{QKeySequence(toolKeys[i])},[this,i]{setTool(static_cast<Tool>(i));});UI::ShortcutRegistry::instance().bindWidget(m_tools[i],id);}
    for(const auto& pair:QList<QPair<QString,QString>>{{"captureUndo","capture.undo"},{"captureRedo","capture.redo"},{"captureCopy","capture.copy"},{"captureSend","capture.canvas"},{"captureCancel","capture.cancel"}})UI::ShortcutRegistry::instance().bindWidget(findChild<QPushButton*>(pair.first),pair.second);
    m_textFrame=new TextFrame(this,m_textSizeButton->menu(),[this](QPushButton* anchor){chooseColor(anchor);});m_textFrame->setObjectName("captureTextFrame");
    auto* textLayout=new QVBoxLayout(m_textFrame);textLayout->setContentsMargins(TextFrame::margins());textLayout->setSpacing(0);
    m_textEditor=new QPlainTextEdit(m_textFrame);m_textEditor->setObjectName("captureTextEditor");textLayout->addWidget(m_textEditor);
    m_textEditor->viewport()->setAutoFillBackground(false);
    static_cast<TextFrame*>(m_textFrame)->onClose=[this]{finishText(false);};
    // The frame starts at its minimum size and grows with the text (to the screen edge).
    connect(m_textEditor,&QPlainTextEdit::textChanged,this,[this]{fitTextFrame();});
    m_textEditor->setStyleSheet(textEditorStyle(m_color));m_textEditor->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    m_textEditor->installEventFilter(this);m_textFrame->hide();
    layout->addLayout(actions);
    tools->setSpacing(3);actions->setSpacing(3);
    m_actionsOpacity=new QGraphicsOpacityEffect(m_toolbar);m_drawingOpacity=new QGraphicsOpacityEffect(m_drawingToolbar);m_toolbar->setGraphicsEffect(m_actionsOpacity);m_drawingToolbar->setGraphicsEffect(m_drawingOpacity);
    m_panelFade=new QVariantAnimation(this);m_panelFade->setEasingCurve(QEasingCurve::InOutCubic);
    connect(m_panelFade,&QVariantAnimation::valueChanged,this,[this](const QVariant& value){setPanelOpacity(value.toReal());});
    connect(m_panelFade,&QVariantAnimation::finished,this,[this]{
        if(m_panelOpacity<0.01){m_toolbar->hide();m_drawingToolbar->hide();m_placingHub=true;if(m_clipboardHub && m_hubOpen)m_clipboardHub->hide();m_placingHub=false;if(!m_dragging)revealPanels();}
    });
    setPanelOpacity(1);
    m_tooltipTimer=new QTimer(this);m_tooltipTimer->setSingleShot(true);m_tooltipTimer->setInterval(120);
    connect(m_tooltipTimer,&QTimer::timeout,this,[this]{if(m_tooltipTarget&&m_tooltipTarget->underMouse())showTooltip(m_tooltipTarget);});
    qApp->installEventFilter(this);
    m_toolbar->hide();m_drawingToolbar->hide();setTool(Tool::Move);
}
CaptureOverlayWidget::~CaptureOverlayWidget(){detachClipboardHub();}
void CaptureOverlayWidget::reportHistoryResult(bool saved,const QString& error) {
    m_historyButton->setIcon(toolIcon(saved?13:14));
    m_historyButton->setToolTip(saved?"Сохранено в Clipboard\nМожно продолжить редактирование":QString("Ошибка сохранения\n%1").arg(error));
    QTimer::singleShot(1800,this,[this]{m_historyButton->setIcon(toolIcon(9));m_historyButton->setToolTip("В Clipboard\nСохранить снимок в историю, продолжить редактирование");});
}
void CaptureOverlayWidget::setImageToTextEnabled(bool enabled){m_textButton->setVisible(enabled);m_toolbar->adjustSize();}
void CaptureOverlayWidget::setSaveEnabled(bool enabled){m_saveButton->setVisible(enabled);m_toolbar->adjustSize();}
void CaptureOverlayWidget::setSettingsEnabled(bool enabled){m_settingsButton->setVisible(enabled);m_toolbar->adjustSize();}
void CaptureOverlayWidget::attachClipboardHub(QWidget* hub) {
    if(m_clipboardHub!=hub)detachClipboardHub();
    m_clipboardHub=hub;m_hubSize=hub->size();m_hubOpen=true;
    m_hubButton->setChecked(true);
    hub->installEventFilter(this);hub->setAttribute(Qt::WA_ShowWithoutActivating,true);
    hub->winId();if(hub->windowHandle())hub->windowHandle()->setTransientParent(windowHandle());
    placeClipboardHub();
}
void CaptureOverlayWidget::detachClipboardHub() {
    m_hubOpen=false;
    m_hubButton->setChecked(false);
    if(m_clipboardHub){m_clipboardHub->removeEventFilter(this);m_clipboardHub->hide();m_clipboardHub->setWindowOpacity(1);if(m_clipboardHub->windowHandle())m_clipboardHub->windowHandle()->setTransientParent(nullptr);}
    m_clipboardHub.clear();
}
void CaptureOverlayWidget::hideEvent(QHideEvent* event){hideTooltip();emit overlayHidden();m_panelFade->stop();m_panelsSuppressed=false;detachClipboardHub();setPanelOpacity(1);QWidget::hideEvent(event);}
void CaptureOverlayWidget::placeClipboardHub() {
    if(!m_clipboardHub || !m_hubOpen || m_panelsSuppressed || m_dragging)return;
    m_placingHub=true;
    if(m_state.area.isEmpty()){m_clipboardHub->hide();m_placingHub=false;return;}
    const QRect selected(mapToGlobal(m_state.area.topLeft()),m_state.area.size());
    auto* monitor=QGuiApplication::screenAt(selected.center());
    const auto available=(monitor?monitor->availableGeometry():geometry()).intersected(geometry());
    const QRect toolbar=m_toolbar->isVisible()?QRect(m_toolbar->mapToGlobal(QPoint()),m_toolbar->size()):QRect();
    const QRect drawing=m_drawingToolbar->isVisible()?QRect(m_drawingToolbar->mapToGlobal(QPoint()),m_drawingToolbar->size()):QRect();
    const auto target=captureHubGeometry(selected,available,m_hubSize,toolbar,drawing);
    m_clipboardHub->setWindowOpacity(m_panelOpacity);m_clipboardHub->setGeometry(target);m_clipboardHub->show();
#ifdef _WIN32
    SetWindowPos(reinterpret_cast<HWND>(m_clipboardHub->winId()),HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
#else
    m_clipboardHub->raise();
#endif
    m_placingHub=false;
}
void CaptureOverlayWidget::startCapture(){QRect geometry;const auto image=ScreenCaptureEngine::captureVirtualScreen(&geometry);startCapture(image,geometry);}
void CaptureOverlayWidget::startCapture(const QImage& image,const QRect& geometry){
    finishText(false);hide();m_backgroundImage=image;m_state={};m_draft.clear();m_undo.clear();m_redo.clear();m_dragging=m_drawing=m_initial=false;m_toolbar->hide();m_drawingToolbar->hide();setTool(Tool::Move);m_hover={};
    if(image.isNull()){emit captureCancelled();return;}
#ifdef _WIN32
    m_previousForeground=reinterpret_cast<quintptr>(GetForegroundWindow());
#endif
    setGeometry(geometry);show();raise();activateWindow();setFocus();update();
}
// Lays the drawing-toolbar buttons out in one column or two.
void CaptureOverlayWidget::arrangeTools() {
    while(auto* item=m_toolGrid->takeAt(0))delete item;
    const int columns=m_twoColumns?2:1;
    for(int i=0;i<m_toolWidgets.size();++i)m_toolGrid->addWidget(m_toolWidgets[i],i/columns,i%columns,Qt::AlignCenter);
    m_drawingToolbar->adjustSize();
}
// Closes the N-gon: its points become the crop of the result (undoable).
void CaptureOverlayWidget::finishNgon() {
    if(m_draft.size()<3){return;}
    m_before=m_state;m_state.polygon=m_draft;m_draft.clear();record();update();
}
void CaptureOverlayWidget::setColor(const QColor& color) {
    m_color=color;m_colorButton->setIcon(colorIcon(m_color));m_colorButton->setToolTip("Цвет: "+m_color.name());
    if(m_textFrame)static_cast<TextFrame*>(m_textFrame)->sync(m_textSize,m_color);
    if(m_textEditor)m_textEditor->setStyleSheet(textEditorStyle(m_color));
}
void CaptureOverlayWidget::chooseColor(QWidget* anchor) {
    const auto picked=UI::pickPresetColor(this,anchor->mapToGlobal(QPoint(0,anchor->height()+2)),m_color);
    if(picked)setColor(*picked);
    setFocus();
}
// Eyedropper: the colour comes from the screenshot itself, never from the marks drawn over it.
void CaptureOverlayWidget::pickColorAt(const QPoint& point) {
    const qreal scale=m_backgroundImage.devicePixelRatio();
    const QPoint pixel(std::clamp(qRound(point.x()*scale),0,std::max(0,m_backgroundImage.width()-1)),std::clamp(qRound(point.y()*scale),0,std::max(0,m_backgroundImage.height()-1)));
    setColor(m_backgroundImage.pixelColor(pixel));
    // Back to the drawing tool that was active before picking.
    setTool(m_toolBeforePick==Tool::Move||m_toolBeforePick==Tool::Eyedropper?Tool::Rectangle:m_toolBeforePick);
}
void CaptureOverlayWidget::setTool(Tool tool){finishText(true);if(tool!=Tool::NgonCrop)m_draft.clear();if(tool==Tool::Eyedropper&&m_tool!=Tool::Eyedropper)m_toolBeforePick=m_tool;m_tool=tool;m_tools[int(tool)]->setChecked(true);setCursor(tool==Tool::Move?Qt::SizeAllCursor:tool==Tool::Text?Qt::IBeamCursor:Qt::CrossCursor);m_textSizeButton->setEnabled(tool==Tool::Text);placeToolbar();}
void CaptureOverlayWidget::fitTextFrame(bool again) {
    if(!m_textFrame || m_textFrame->isHidden())return;
    const QMargins extra=TextFrame::margins();
    const QFontMetrics metrics(m_textEditor->font());
    int longest=0;for(const auto& line:m_textEditor->toPlainText().split(QChar(10)))longest=std::max(longest,metrics.horizontalAdvance(line));
    const int wantWidth=longest+2*3+2*4+16+extra.left()+extra.right();
    const int lineCount=std::max(1,int(std::ceil(m_textEditor->document()->size().height()/std::max(1,metrics.lineSpacing()))));
    const int wantHeight=lineCount*metrics.lineSpacing()+2*3+2*4+6+extra.top()+extra.bottom();
    QRect r=m_textFrame->geometry();
    const QSize target=QSize(std::max(r.width(),wantWidth),std::max(r.height(),wantHeight)).boundedTo(size());
    if(target==r.size())return;
    r.setSize(target);
    r.moveLeft(std::clamp(r.left(),0,std::max(0,width()-r.width())));r.moveTop(std::clamp(r.top(),0,std::max(0,height()-r.height())));
    m_textFrame->setGeometry(r);
    if(again)QTimer::singleShot(0,this,[this]{fitTextFrame(false);}); // wrapping settles after the first resize
}
void CaptureOverlayWidget::beginText(const QPoint& point,const QSize& requested) {
    // The frame adds a title bar and a border around the requested text area.
    const QMargins extra=TextFrame::margins();
    (void)requested;
    // Minimal frame: just the title bar elements and one line of text.
    QFont lineFont("Segoe UI");lineFont.setPixelSize(m_textSize);const QFontMetrics lineMetrics(lineFont);
    const QSize size(TextFrame::minimumWidth(),lineMetrics.lineSpacing()+2*3+2*4+6+extra.top()+extra.bottom());
    const QPoint origin(std::clamp(point.x()-extra.left(),0,std::max(0,width()-size.width())),std::clamp(point.y()-extra.top(),0,std::max(0,height()-size.height())));
    m_textEditor->clear();
    auto font=m_textEditor->font();font.setFamily("Segoe UI");font.setPixelSize(m_textSize);m_textEditor->setFont(font);
    static_cast<TextFrame*>(m_textFrame)->setLimit(rect());static_cast<TextFrame*>(m_textFrame)->sync(m_textSize,m_color);
    m_textFrame->setGeometry(QRect(origin,size));
    for(auto* shortcut:m_shortcuts)shortcut->setEnabled(false);
    m_textFrame->show();m_textFrame->raise();m_textEditor->setFocus();
}
void CaptureOverlayWidget::finishText(bool apply) {
    if(!m_textFrame || m_textFrame->isHidden())return;
    const auto text=m_textEditor->toPlainText();
    // The frame may have been moved or resized: anchor the mark to the editor as it is now.
    m_textAnchor=m_textEditor->mapTo(this,QPoint(0,0))-m_state.area.topLeft();
    const QSize editorSize=m_textEditor->size();m_textFrame->hide();
    for(auto* shortcut:m_shortcuts)shortcut->setEnabled(true);
    if(apply && !text.trimmed().isEmpty()) {
        m_before=m_state;m_state.marks.append({Tool::Text,{},m_textAnchor,m_textAnchor+QPointF(editorSize.width(),editorSize.height()),m_color,m_width,text,m_textSize});record();
    }
    setFocus();update();
}
void CaptureOverlayWidget::setHubChecked(bool checked){QSignalBlocker block(m_hubButton);m_hubButton->setChecked(checked);}
QRect CaptureOverlayWidget::hubGeometry(QSize desired) const {
    if(m_state.area.isEmpty())return {};
    const QRect selected(mapToGlobal(m_state.area.topLeft()),m_state.area.size());
    auto* monitor=QGuiApplication::screenAt(selected.center());
    const auto available=(monitor?monitor->availableGeometry():geometry()).intersected(geometry());
    const QRect toolbar=m_toolbar->isVisible()?QRect(m_toolbar->mapToGlobal(QPoint()),m_toolbar->size()):QRect();
    const QRect drawing=m_drawingToolbar->isVisible()?QRect(m_drawingToolbar->mapToGlobal(QPoint()),m_drawingToolbar->size()):QRect();
    return captureHubGeometry(selected,available,desired,toolbar,drawing);
}
void CaptureOverlayWidget::setBuiltInTooltips(bool enabled){m_builtInTooltips=enabled;if(!enabled)hideTooltip();}
void CaptureOverlayWidget::hideTooltip() {
    if(m_tooltipTimer)m_tooltipTimer->stop();
    m_tooltipTarget.clear();
    if(m_tooltip){m_tooltip->hide();m_tooltip->deleteLater();m_tooltip=nullptr;}
}
// Same card as the application tooltip: bold title, shortcut badge, grey description; shown above the button.
void CaptureOverlayWidget::showTooltip(QWidget* button) {
    if(!button||!button->isVisible())return;
    const QStringList lines=button->toolTip().trimmed().split('\n');
    QString title=lines.value(0).trimmed(),badge;
    const auto match=QRegularExpression(R"(\s*[\(\[]([^()\[\]]+)[\)\]]\s*$)").match(title);
    if(match.hasMatch()){badge=match.captured(1);title=title.left(match.capturedStart()).trimmed();}
    QStringList description;for(int i=1;i<lines.size();++i)if(!lines[i].trimmed().isEmpty())description<<lines[i].trimmed();
    if(title.isEmpty())return;
    if(m_tooltip){m_tooltip->hide();m_tooltip->deleteLater();}
    auto* tip=new QWidget(nullptr,Qt::ToolTip|Qt::FramelessWindowHint|Qt::NoDropShadowWindowHint|Qt::WindowDoesNotAcceptFocus);
    m_tooltip=tip;
    tip->setAttribute(Qt::WA_TranslucentBackground,true);tip->setAttribute(Qt::WA_ShowWithoutActivating,true);tip->setAttribute(Qt::WA_TransparentForMouseEvents,true);
    auto* root=new QVBoxLayout(tip);root->setContentsMargins(10,10,10,10);root->setSizeConstraint(QLayout::SetFixedSize);
    auto* card=new QWidget(tip);card->setObjectName("captureTooltipCard");
    card->setStyleSheet("#captureTooltipCard {background-color:#171f2c;border:1px solid #334155;border-radius:7px;}");
    auto* shadow=new QGraphicsDropShadowEffect(card);shadow->setBlurRadius(16);shadow->setColor(QColor(0,0,0,170));shadow->setOffset(0,4);card->setGraphicsEffect(shadow);
    auto* column=new QVBoxLayout(card);column->setContentsMargins(10,8,12,8);column->setSpacing(3);
    auto* header=new QHBoxLayout;header->setSpacing(8);
    auto* titleLabel=new QLabel(title,card);titleLabel->setTextFormat(Qt::PlainText);
    titleLabel->setStyleSheet("color:#f8fafc;background:transparent;border:none;font-size:13px;font-weight:700;");
    header->addWidget(titleLabel);
    if(!badge.isEmpty()){
        auto* badgeLabel=new QLabel(badge,card);
        badgeLabel->setStyleSheet("background-color:rgba(14,165,233,0.12);color:#38bdf8;border:1px solid rgba(56,189,248,0.55);border-radius:4px;padding:1px 6px;font-size:11px;font-weight:700;");
        header->addWidget(badgeLabel,0,Qt::AlignVCenter);
    }
    column->addLayout(header);
    if(!description.isEmpty()){
        auto* text=new QLabel(description.join('\n'),card);text->setTextFormat(Qt::PlainText);
        text->setStyleSheet("color:#94a3b8;background:transparent;border:none;font-size:11px;");
        column->addWidget(text);
    }
    root->addWidget(card);
    tip->adjustSize();
    const QPoint top=button->mapToGlobal(QPoint(button->width()/2,0));
    auto* screen=QGuiApplication::screenAt(top);const QRect area=screen?screen->geometry():geometry();
    // The 10 px margin around the card holds its shadow; the card itself ends 2 px above the button.
    int x=std::clamp(top.x()-tip->width()/2,area.left(),std::max(area.left(),area.right()+1-tip->width()));
    int y=top.y()-tip->height()+8;
    if(y<area.top())y=button->mapToGlobal(QPoint(0,button->height())).y()-8;
    tip->move(x,y);tip->show();
}
bool CaptureOverlayWidget::eventFilter(QObject* object,QEvent* event) {
    if(m_builtInTooltips&&m_tooltipTimer) {
        auto* button=qobject_cast<QPushButton*>(object);
        if(button&&(m_toolbar->isAncestorOf(button)||m_drawingToolbar->isAncestorOf(button))) {
            switch(event->type()) {
            case QEvent::ToolTip:return true;
            case QEvent::Enter:if(!button->toolTip().isEmpty()){m_tooltipTarget=button;m_tooltipTimer->start();}break;
            case QEvent::Leave:case QEvent::MouseButtonPress:case QEvent::Hide:if(m_tooltipTarget==button)hideTooltip();break;
            default:break;
            }
        }
    }
    if(object==m_clipboardHub && !m_placingHub && event->type()==QEvent::Hide){m_hubOpen=false;m_hubButton->setChecked(false);}
    if(object==m_textEditor && event->type()==QEvent::KeyPress) {
        auto* key=static_cast<QKeyEvent*>(event);
        if(key->key()==Qt::Key_Escape){finishText(false);return true;}
        if((key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter) && !key->modifiers().testFlag(Qt::ShiftModifier)){finishText(true);return true;}
    }
    auto* target=qobject_cast<QWidget*>(object);
    const bool editing=m_textFrame && !m_textFrame->isHidden() && target && (target==m_textFrame || m_textFrame->isAncestorOf(target));
    if(isVisible() && target && (target==this || isAncestorOf(target)) && !editing &&
       (event->type()==QEvent::ShortcutOverride || event->type()==QEvent::KeyPress)) {
        auto* key=static_cast<QKeyEvent*>(event);
        bool command=false;for(const auto& entry:UI::ShortcutRegistry::instance().commands())if(entry.category=="Скриншот"&&UI::ShortcutRegistry::instance().matches(entry.id,key)){command=true;break;}
        if(command) {key->accept();if(event->type()==QEvent::KeyPress)keyPressEvent(key);return true;}
    }
    return QWidget::eventFilter(object,event);
}
QRect CaptureOverlayWidget::magnifierRect() const {
    constexpr int gap=22, margin=4;
    QRect fallback;
    for(const int size:{120,96,80,64,48,32}) {
    const QSize extent(std::min(size,std::max(1,width()-2*margin)),std::min(size,std::max(1,height()-2*margin)));
    auto fit=[&](QPoint point) {
        return QRect(QPoint(std::clamp(point.x(),margin,std::max(margin,width()-extent.width()-margin)),
                            std::clamp(point.y(),margin,std::max(margin,height()-extent.height()-margin))),extent);
    };
    // Prefer diagonally opposite the selection, with mixed drag directions and
    // monitor edges handled as well. Never clamp blindly back onto the frame.
    QVector<QPoint> candidates{
        m_hover+QPoint(gap,gap),m_hover-QPoint(extent.width()+gap,extent.height()+gap),
        m_hover+QPoint(gap,-extent.height()-gap),m_hover+QPoint(-extent.width()-gap,gap)};
    const QRect blocked=m_state.area.isEmpty()?QRect():m_state.area.adjusted(-8,-8,8,8);
    const QRect cursor(m_hover-QPoint(8,8),QSize(17,17));
    if(!blocked.isEmpty()) {
        candidates.append(QPoint(blocked.right()+gap,m_hover.y()-extent.height()/2));
        candidates.append(QPoint(blocked.left()-gap-extent.width(),m_hover.y()-extent.height()/2));
        candidates.append(QPoint(m_hover.x()-extent.width()/2,blocked.bottom()+gap));
        candidates.append(QPoint(m_hover.x()-extent.width()/2,blocked.top()-gap-extent.height()));
    }
    QRect best=fit(candidates.front());
    int leastOverlap=extent.width()*extent.height()+1;
    for(const auto& point:candidates) {
        const auto candidate=fit(point);
        const auto overlap=candidate.intersected(blocked);
        const int pixels=overlap.width()*overlap.height();
        if(pixels==0 && !candidate.intersects(cursor))return candidate;
        if(pixels<leastOverlap) {leastOverlap=pixels;best=candidate;}
    }
        if(fallback.isNull())fallback=best;
    }
    // A selection covering the entire screen leaves no outside space.
    return fallback;
}
int CaptureOverlayWidget::edgeAt(const QPoint& p) const {
    if(m_state.area.isEmpty()||!m_state.area.adjusted(-7,-7,7,7).contains(p))return 0;
    int edges=0;if(std::abs(p.x()-m_state.area.left())<=7)edges|=1;if(std::abs(p.x()-m_state.area.right())<=7)edges|=2;
    if(std::abs(p.y()-m_state.area.top())<=7)edges|=4;if(std::abs(p.y()-m_state.area.bottom())<=7)edges|=8;return edges;
}
void CaptureOverlayWidget::drawMark(QPainter& p,const Mark& mark) const {
    p.setPen(QPen(mark.color,mark.width,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.setBrush(Qt::NoBrush);
    if(mark.tool==Tool::Text){p.save();p.setRenderHint(QPainter::TextAntialiasing);QFont font("Segoe UI");font.setPixelSize(mark.textSize);p.setFont(font);p.drawText(QRectF(mark.first,mark.last).adjusted(4,4,-4,-4),Qt::AlignLeft|Qt::AlignTop|Qt::TextWordWrap,mark.text);p.restore();}
    else if(mark.tool==Tool::Rectangle)p.drawRect(QRectF(mark.first,mark.last).normalized());
    else if(mark.tool==Tool::SizeRectangle) { // outlined rectangle with its size in physical pixels
        const QRectF box=QRectF(mark.first,mark.last).normalized();p.drawRect(box);
        const qreal dpr=m_backgroundImage.devicePixelRatio();
        const QString label=QString("%1 × %2 px").arg(qRound(box.width()*dpr)).arg(qRound(box.height()*dpr));
        p.save();QFont font("Segoe UI");font.setPixelSize(12);font.setBold(true);p.setFont(font);
        const QFontMetrics metrics(font);const QSizeF badgeSize(metrics.horizontalAdvance(label)+14,20);
        const qreal y=box.top()-badgeSize.height()-3>=0?box.top()-badgeSize.height()-3:box.top()+3;
        const QRectF badge(box.left(),y,badgeSize.width(),badgeSize.height());
        p.setPen(Qt::NoPen);p.setBrush(mark.color);p.drawRoundedRect(badge,4,4);
        p.setPen(mark.color.lightnessF()>0.6?QColor("#0b1420"):QColor(Qt::white));p.drawText(badge,Qt::AlignCenter,label);p.restore();
    }
    else if(mark.tool==Tool::FilledRectangle){p.setPen(Qt::NoPen);p.setBrush(mark.color);p.drawRect(QRectF(mark.first,mark.last).normalized());}
    else if(mark.tool==Tool::Pencil)p.drawPath(mark.path);
    else {p.drawLine(mark.first,mark.last);if(mark.tool==Tool::Arrow){const auto d=mark.last-mark.first;const qreal len=std::hypot(d.x(),d.y());if(len>1){const QPointF unit=d/len,normal(-unit.y(),unit.x());const qreal head=std::min(len*.5,std::max(12.,mark.width*4));p.drawLine(mark.last,mark.last-unit*head+normal*head*.5);p.drawLine(mark.last,mark.last-unit*head-normal*head*.5);}}}
}
void CaptureOverlayWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);p.drawImage(0,0,m_backgroundImage);p.setRenderHint(QPainter::Antialiasing);
    const auto area=m_state.area;
    p.save();p.setClipRegion(QRegion(rect()).subtracted(QRegion(area)));p.fillRect(rect(),QColor(0,0,0,135));p.restore();
    if(!area.isEmpty()){
        p.save();p.setClipRect(area);p.translate(area.topLeft());for(const auto& mark:m_state.marks)drawMark(p,mark);if(m_drawing){if(m_tool==Tool::Text){p.setPen(QPen(QColor("#00d2ff"),1,Qt::DashLine));p.setBrush(Qt::NoBrush);p.drawRect(QRectF(m_preview.first,m_preview.last).normalized());}else drawMark(p,m_preview);}
        if(m_state.polygon.size()>=3) { // outside the N-gon is dimmed: it is replaced by neighbouring pixels in the result
            QPainterPath all;all.addRect(QRectF(QPointF(0,0),QSizeF(area.size())));QPainterPath keep;keep.addPolygon(QPolygonF(m_state.polygon));keep.closeSubpath();
            p.setPen(Qt::NoPen);p.setBrush(QColor(0,0,0,150));p.drawPath(all.subtracted(keep));
            p.setPen(QPen(QColor("#00d2ff"),1.5,Qt::DashLine));p.setBrush(Qt::NoBrush);p.drawPolygon(QPolygonF(m_state.polygon));
        }
        if(!m_draft.isEmpty()) {
            QPolygonF line(m_draft);line<<QPointF(m_hover-area.topLeft());
            p.setPen(QPen(QColor("#00d2ff"),1.5));p.setBrush(Qt::NoBrush);p.drawPolyline(line);p.setBrush(QColor("#ffffff"));
            for(int i=0;i<m_draft.size();++i){const qreal r=i==0&&m_draft.size()>=3?6:3.5;p.drawEllipse(m_draft[i],r,r);}
        }
        p.restore();
        p.setPen(QPen(QColor("#00d2ff"),1.5));p.setBrush(Qt::NoBrush);p.drawRect(area);
        if(!m_initial){p.setBrush(QColor("#00d2ff"));for(const auto& point:QVector<QPoint>{area.topLeft(),area.topRight(),area.bottomLeft(),area.bottomRight(),QPoint(area.center().x(),area.top()),QPoint(area.center().x(),area.bottom()),QPoint(area.left(),area.center().y()),QPoint(area.right(),area.center().y())})p.drawRect(QRectF(point.x()-3,point.y()-3,6,6));}
        const qreal dpr=m_backgroundImage.devicePixelRatio();const QString label=QString("%1 × %2 px").arg(qRound(area.width()*dpr)).arg(qRound(area.height()*dpr));
        QRect badge(area.x(),std::max(0,area.y()-27),170,23);p.fillRect(badge,QColor("#111c2b"));p.setPen(QColor("#dce8f5"));p.drawText(badge,Qt::AlignCenter,label);
    }else{
        p.setPen(QColor("#dce8f5"));p.drawText(rect().adjusted(20,20,-20,-20),Qt::AlignTop|Qt::AlignHCenter,"Выделите область • Esc — отмена");
    }
    if(area.isEmpty() || (m_dragging && m_initial) || (m_tool==Tool::Eyedropper && !m_state.area.isEmpty())) {
        const qreal scale=m_backgroundImage.devicePixelRatio();
        const QRect sample(qRound((m_hover.x()-10)*scale),qRound((m_hover.y()-10)*scale),qRound(20*scale),qRound(20*scale));
        auto pixels=m_backgroundImage.copy(sample.intersected(m_backgroundImage.rect()));pixels.setDevicePixelRatio(1);
        const QRect loupe=magnifierRect();p.drawImage(loupe,pixels);p.setPen(QPen(QColor("#00d2ff"),1));p.setBrush(Qt::NoBrush);p.drawRect(loupe);p.drawLine(loupe.center().x(),loupe.top(),loupe.center().x(),loupe.bottom());p.drawLine(loupe.left(),loupe.center().y(),loupe.right(),loupe.center().y());
        if(m_tool==Tool::Eyedropper) { // colour under the cursor: swatch and HEX below the loupe
            const QColor under=m_backgroundImage.pixelColor(QPoint(std::clamp(qRound(m_hover.x()*scale),0,std::max(0,m_backgroundImage.width()-1)),std::clamp(qRound(m_hover.y()*scale),0,std::max(0,m_backgroundImage.height()-1))));
            const QRect label(loupe.left(),loupe.bottom()+4,loupe.width(),20);
            p.fillRect(label,QColor("#111c2b"));p.fillRect(QRect(label.left()+4,label.top()+4,12,12),under);p.setPen(QColor("#dce8f5"));p.drawText(label.adjusted(22,0,0,0),Qt::AlignVCenter|Qt::AlignLeft,under.name());
        }
    }
}
void CaptureOverlayWidget::setPanelOpacity(qreal opacity) {
    m_panelOpacity=opacity;setProperty("capturePanelOpacity",opacity);
    m_actionsOpacity->setOpacity(opacity);m_drawingOpacity->setOpacity(opacity);
    if(m_clipboardHub && m_hubOpen)m_clipboardHub->setWindowOpacity(opacity);
}
void CaptureOverlayWidget::fadePanelsOut() {
    // No fade-out while the selection is dragged: the panels vanish at once and only fade in again.
    m_panelFade->stop();m_panelsSuppressed=true;setPanelOpacity(0);
    m_toolbar->hide();m_drawingToolbar->hide();
    m_placingHub=true;if(m_clipboardHub && m_hubOpen)m_clipboardHub->hide();m_placingHub=false;
    emit panelsHidden();
}
void CaptureOverlayWidget::revealPanels() {
    if(m_dragging)return;
    m_panelsSuppressed=false;setPanelOpacity(0);placeToolbar();
    m_panelFade->setDuration(180);m_panelFade->setStartValue(0.);m_panelFade->setEndValue(1.);m_panelFade->start();
}
void CaptureOverlayWidget::placeToolbar(){
    if(m_dragging || m_panelsSuppressed)return;
    if(m_state.area.isEmpty()){m_toolbar->hide();m_drawingToolbar->hide();placeClipboardHub();emit panelsHidden();return;}
    m_toolbar->adjustSize();m_drawingToolbar->adjustSize();
    const QRect selected(mapToGlobal(m_state.area.topLeft()),m_state.area.size());
    auto* monitor=QGuiApplication::screenAt(selected.center());
    const auto available=(monitor?monitor->availableGeometry():geometry()).intersected(geometry());
    const auto panels=capturePanelGeometry(selected,available,m_toolbar->size(),m_drawingToolbar->size());
    m_toolbar->move(mapFromGlobal(panels.actions.topLeft()));m_drawingToolbar->move(mapFromGlobal(panels.drawing.topLeft()));
    m_toolbar->show();m_toolbar->raise();m_drawingToolbar->show();m_drawingToolbar->raise();
    m_undoButton->setEnabled(!m_undo.isEmpty());m_redoButton->setEnabled(!m_redo.isEmpty());placeClipboardHub();emit panelsPlaced();
}
void CaptureOverlayWidget::record(){m_undo.append(m_before);if(m_undo.size()>100)m_undo.removeFirst();m_redo.clear();placeToolbar();update();}
void CaptureOverlayWidget::undo(){finishText(true);if(!m_draft.isEmpty()){m_draft.removeLast();update();return;}if(m_undo.isEmpty()||m_dragging)return;m_redo.append(m_state);m_state=m_undo.takeLast();placeToolbar();update();}
void CaptureOverlayWidget::redo(){finishText(true);if(m_redo.isEmpty()||m_dragging)return;m_undo.append(m_state);m_state=m_redo.takeLast();placeToolbar();update();}
void CaptureOverlayWidget::mousePressEvent(QMouseEvent* e){
    finishText(e->button()!=Qt::RightButton);
    if(e->button()==Qt::RightButton){cancelCapture();return;}if(e->button()!=Qt::LeftButton)return;
    setFocus();
    if(m_tool==Tool::Eyedropper&&!m_state.area.isEmpty()){pickColorAt(e->pos());update();return;}
    if(m_tool==Tool::NgonCrop&&!m_state.area.isEmpty()&&m_state.area.contains(e->pos())) {
        const QPointF local=e->pos()-m_state.area.topLeft();
        // A click on the first point (or the closing double click) completes the polygon.
        if(m_draft.size()>=3&&std::hypot(local.x()-m_draft.first().x(),local.y()-m_draft.first().y())<=9)finishNgon();
        else m_draft.append(local);
        update();return;
    }
    m_draft.clear(); // moving or resizing the area ends an unfinished polygon
    m_before=m_state;m_start=e->pos();m_hover=m_start;m_edges=edgeAt(m_start);m_dragging=true;m_initial=m_state.area.isEmpty();m_drawing=false;
    if(m_initial){m_state.area=QRect(m_start,QSize(1,1));}
    else if(!m_edges&&m_state.area.contains(m_start)&&m_tool!=Tool::Move){m_drawing=true;const QPointF local=m_start-m_state.area.topLeft();m_preview={m_tool,{},local,local,m_color,m_width};m_preview.path.moveTo(local);}
    else if(!m_edges&&!m_state.area.contains(m_start)){m_dragging=false;placeToolbar();}
    if(m_dragging && !m_drawing)fadePanelsOut();update();
}
void CaptureOverlayWidget::mouseMoveEvent(QMouseEvent* e){
    const auto pos=e->pos();m_hover=pos;
    if(m_tool==Tool::NgonCrop&&!m_draft.isEmpty())update(); // rubber band to the cursor
    if(m_tool==Tool::Eyedropper&&!m_dragging){update();return;}
    if(m_state.area.isEmpty()&&!m_dragging){update();return;}
    if(!m_dragging){const int edges=edgeAt(pos);setCursor((edges&3)&&(edges&12)?((edges==5||edges==10)?Qt::SizeFDiagCursor:Qt::SizeBDiagCursor):(edges&3)?Qt::SizeHorCursor:(edges&12)?Qt::SizeVerCursor:m_tool==Tool::Move?Qt::SizeAllCursor:m_tool==Tool::Text?Qt::IBeamCursor:Qt::CrossCursor);return;}
    if(m_initial)m_state.area=QRect(m_start,pos).normalized().intersected(rect());
    else if(m_drawing){const QPoint clipped(std::clamp(pos.x(),m_state.area.left(),m_state.area.right()),std::clamp(pos.y(),m_state.area.top(),m_state.area.bottom()));m_preview.last=clipped-m_state.area.topLeft();if(m_tool==Tool::Pencil)m_preview.path.lineTo(m_preview.last);}
    else if(m_edges){QRect area=m_before.area;if(m_edges&1)area.setLeft(std::clamp(pos.x(),0,area.right()-3));if(m_edges&2)area.setRight(std::clamp(pos.x(),area.left()+3,width()-1));if(m_edges&4)area.setTop(std::clamp(pos.y(),0,area.bottom()-3));if(m_edges&8)area.setBottom(std::clamp(pos.y(),area.top()+3,height()-1));m_state=m_before;m_state.area=area;const auto shift=m_before.area.topLeft()-area.topLeft();for(auto& mark:m_state.marks){mark.first+=shift;mark.last+=shift;mark.path.translate(shift);}for(auto& point:m_state.polygon)point+=shift;}
    else {const auto delta=pos-m_start;auto area=m_before.area.translated(delta);area.moveLeft(std::clamp(area.left(),0,std::max(0,width()-area.width())));area.moveTop(std::clamp(area.top(),0,std::max(0,height()-area.height())));m_state.area=area;}
    update();
}
void CaptureOverlayWidget::mouseDoubleClickEvent(QMouseEvent* e){
    if(e->button()==Qt::LeftButton&&m_tool==Tool::NgonCrop&&m_draft.size()>=3){finishNgon();return;}
    QWidget::mouseDoubleClickEvent(e);
}
void CaptureOverlayWidget::mouseReleaseEvent(QMouseEvent* e){
    if(e->button()!=Qt::LeftButton||!m_dragging)return;mouseMoveEvent(e);m_dragging=false;
    if(m_panelsSuppressed && m_panelFade->state()!=QAbstractAnimation::Running)revealPanels();
    if(m_state.area.width()<4||m_state.area.height()<4){m_state=m_before;m_initial=false;placeToolbar();update();return;}
    if(m_drawing && m_tool==Tool::Text) {
        const QRect region=QRectF(m_preview.first,m_preview.last).normalized().toAlignedRect().translated(m_state.area.topLeft()).intersected(m_state.area);
        m_drawing=false;m_initial=false;placeToolbar();
        if(region.width()>=24 && region.height()>=24)beginText(region.topLeft(),region.size());else beginText(m_start);
        update();return;
    }
    bool changed=m_state.area!=m_before.area;
    if(m_drawing){if(m_preview.first!=m_preview.last){m_state.marks.append(m_preview);changed=true;}m_drawing=false;}
    m_initial=false;if(changed)record();else placeToolbar();update();
}
QImage CaptureOverlayWidget::resultImage() const {
    if(m_state.area.isEmpty())return {};
    const qreal scale=m_backgroundImage.devicePixelRatio();const auto area=m_state.area;
    QImage image=m_backgroundImage.copy(QRect(qRound(area.x()*scale),qRound(area.y()*scale),qRound(area.width()*scale),qRound(area.height()*scale)).intersected(m_backgroundImage.rect()));image.setDevicePixelRatio(1);
    QPainter p(&image);p.setRenderHint(QPainter::Antialiasing);p.scale(scale,scale);for(const auto& mark:m_state.marks)drawMark(p,mark);p.end();
    if(m_state.polygon.size()>=3&&!image.isNull()) {
        // N-gon crop: keep the polygon's bounding box and fill everything outside it from the nearest inside pixels.
        std::vector<QPointF> normalized;QPolygonF scaled;
        for(const auto& point:m_state.polygon){scaled<<point*scale;normalized.push_back(QPointF(point.x()*scale/image.width(),point.y()*scale/image.height()));}
        const QRect box=scaled.boundingRect().toAlignedRect().intersected(image.rect());
        if(box.width()>=2&&box.height()>=2){QImage crop=image.copy(box);Canvas::fillOutsidePolygon(crop,normalized,box,image.size());return crop;}
    }
    return image;
}
void CaptureOverlayWidget::dismiss(bool restoreFocus) {
    hide();
#ifdef _WIN32
    const auto previous=reinterpret_cast<HWND>(m_previousForeground);
    if(restoreFocus && previous && IsWindow(previous)) {
        SetForegroundWindow(previous);
        QTimer::singleShot(0,this,[previous]{if(IsWindow(previous))SetForegroundWindow(previous);});
    }
#else
    Q_UNUSED(restoreFocus);
#endif
}
void CaptureOverlayWidget::cancelCapture(){finishText(false);dismiss(true);emit captureCancelled();}
void CaptureOverlayWidget::complete(bool copy){finishText(true);const auto image=resultImage();if(image.isNull())return;dismiss(copy);if(copy){QApplication::clipboard()->setImage(image);emit regionCopied(image);}else emit regionCaptured(image);}
void CaptureOverlayWidget::keyPressEvent(QKeyEvent* e){
    auto& registry=UI::ShortcutRegistry::instance();
    if(registry.matches("capture.undo",e)){undo();return;}
    if(registry.matches("capture.redo",e)){redo();return;}
    if(registry.matches("capture.copy",e)){complete(true);return;}
    if(registry.matches("capture.cancel",e)){cancelCapture();return;}
    if(registry.matches("capture.canvas",e)){complete(false);return;}
    for(int i=0;i<kToolCount;++i)if(registry.matches("capture.tool"+QString::number(i),e)){setTool(static_cast<Tool>(i));return;}
    QWidget::keyPressEvent(e);
}
}
