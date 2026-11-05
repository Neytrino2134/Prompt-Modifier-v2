#include "VectorIcons.h"
#include "ThemePalette.h"
#include <QSvgRenderer>
#include <QPainter>
#include <QHash>
#include <QCache>
#include <QIconEngine>
#include <QApplication>
#include <QLabel>
#include <QPainterPath>
#include <cmath>
#include <algorithm>

namespace UI {
namespace {
bool secondaryIcon(IconType) {return false;} // Ordinary UI actions share the primary accent.
struct PixmapSource {IconType type;int size;QString color;};
QHash<qint64,PixmapSource> labelSources;
QHash<qint64,bool> iconRoles;
bool pixelIcon(IconType type){return type>=IconType::PxGrid && type<=IconType::PxChevronUp;}
// 11x11 grid, 1px strokes centred on pixel centres (x.5): exactly crisp at size 11, as sharp as possible when scaled.
QPixmap renderPixel(IconType type,int size,const QColor& color) {
    QPixmap image(size,size);image.fill(Qt::transparent);
    QPainter p(&image);p.setRenderHint(QPainter::Antialiasing);
    const double s=size/11.0;p.scale(s,s);
    p.setPen(QPen(color,std::max(1.0,std::round(s))/s,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.setBrush(Qt::NoBrush);
    const auto eye=[&]{
        QPainterPath almond;almond.moveTo(0.5,5.5);almond.quadTo(5.5,-0.5,10.5,5.5);almond.quadTo(5.5,11.5,0.5,5.5);
        p.drawPath(almond);p.drawEllipse(QPointF(5.5,5.5),1.5,1.5);
    };
    switch(type) {
    case IconType::PxGrid:
        for(double x:{0.5,6.5})for(double y:{0.5,6.5})p.drawRect(QRectF(x,y,4,4));break;
    case IconType::PxCapsules:
        p.drawRoundedRect(QRectF(0.5,1.5,10,3),1.5,1.5);p.drawRoundedRect(QRectF(0.5,6.5,10,3),1.5,1.5);break;
    case IconType::PxSearch:
        p.drawEllipse(QPointF(4.5,4.5),3.5,3.5);p.drawLine(QPointF(7.2,7.2),QPointF(10,10));break;
    case IconType::PxVideo:
        p.drawRect(QRectF(0.5,2.5,6,6));p.drawPolygon(QPolygonF{QPointF(7.5,5.5),QPointF(10.5,3.5),QPointF(10.5,7.5)});break;
    case IconType::PxUser: {
        p.drawEllipse(QPointF(5.5,3.5),2.5,2.5);
        QPainterPath shoulders;shoulders.arcMoveTo(QRectF(1.5,6.5,8,8),0);shoulders.arcTo(QRectF(1.5,6.5,8,8),0,180);p.drawPath(shoulders);break;}
    case IconType::PxEye: eye();break;
    case IconType::PxEyeOff: eye();p.drawLine(QPointF(1.5,10),QPointF(9.5,1));break;
    case IconType::PxChevronDown: p.drawPolyline(QPolygonF{QPointF(1.5,3.5),QPointF(5.5,7.5),QPointF(9.5,3.5)});break;
    case IconType::PxChevronUp: p.drawPolyline(QPolygonF{QPointF(1.5,7.5),QPointF(5.5,3.5),QPointF(9.5,7.5)});break;
    default: break;
    }
    return image;
}
QPixmap render(IconType type,int size,const QString& source) {
    const auto color=Theme::icon(QColor(source),secondaryIcon(type)).name();
    static QCache<QString,QPixmap> cache(16*1024);
    const auto key=QString("%1/%2/%3").arg(int(type)).arg(size).arg(color);
    if(auto* image=cache.object(key))return *image;
    if(pixelIcon(type)){auto image=renderPixel(type,size,QColor(color));cache.insert(key,new QPixmap(image),qMax(1,size*size*4/1024));return image;}
    auto svg=VectorIcons::getSvgTemplate(type);svg.replace("COLOR",color);
    QPixmap image(size,size);image.fill(Qt::transparent);
    QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);painter.setRenderHint(QPainter::SmoothPixmapTransform);
    QSvgRenderer renderer(svg.toUtf8());renderer.render(&painter);painter.end();
    cache.insert(key,new QPixmap(image),qMax(1,size*size*4/1024));return image;
}
// QIcon keeps a live vector engine, rather than a raster frozen to the old theme.
class ThemeIconEngine final:public QIconEngine {
public:
    ThemeIconEngine(IconType type,QString normal,QString active,QString hover):type(type),normal(std::move(normal)),active(std::move(active)),hover(std::move(hover)){}
    QIconEngine* clone() const override{return new ThemeIconEngine(*this);}
    QString key() const override{return "PromptModifierThemeIcon";}
    QPixmap pixmap(const QSize& size,QIcon::Mode mode,QIcon::State state) override {
        const auto color=mode==QIcon::Disabled?QString("#53677d"):state==QIcon::On?active:mode==QIcon::Active?hover:normal;
        return render(type,qMax(1,qMax(size.width(),size.height())),color);
    }
    void paint(QPainter* painter,const QRect& rect,QIcon::Mode mode,QIcon::State state) override {
        const auto image=pixmap(rect.size()*painter->device()->devicePixelRatioF(),mode,state);
        painter->drawPixmap(rect,image);
    }
    QSize actualSize(const QSize& size,QIcon::Mode,QIcon::State) override{return size;}
private:
    IconType type;QString normal,active,hover;
};
}
QPixmap VectorIcons::getPixmap(IconType type,int size,const QString& color) {
    auto image=render(type,size,color);labelSources.insert(image.cacheKey(),{type,size,color});return image;
}
QIcon VectorIcons::get(IconType type,int size,const QString& normal,const QString& active,const QString& hover) {
    static QHash<QString,QIcon> cache;
    const auto key=QString("%1/%2/%3/%4/%5").arg(int(type)).arg(size).arg(normal,active,hover);
    if(auto i=cache.constFind(key);i!=cache.cend())return *i;
    QIcon icon(new ThemeIconEngine(type,normal,active,hover));iconRoles.insert(icon.cacheKey(),secondaryIcon(type));
    if(cache.size()>512)cache.clear();cache.insert(key,icon);return icon;
}
bool VectorIcons::usesSecondaryAccent(const QIcon& icon){return iconRoles.value(icon.cacheKey(),false);}
QPixmap VectorIcons::retheme(const QPixmap& old) {
    const auto found=labelSources.constFind(old.cacheKey());
    if(found==labelSources.cend())return old;
    const auto source=*found;auto image=getPixmap(source.type,source.size,source.color);image.setDevicePixelRatio(old.devicePixelRatio());
    return image;
}
void VectorIcons::refreshThemeIcons() {
    for(auto* widget:QApplication::allWidgets()) {
        if(auto* label=qobject_cast<QLabel*>(widget)) {
            const auto old=label->pixmap();if(labelSources.contains(old.cacheKey()))label->setPixmap(retheme(old));
        }
        widget->update();
    }
}
}