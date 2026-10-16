#include "VectorIcons.h"
#include "ThemePalette.h"
#include <QSvgRenderer>
#include <QPainter>
#include <QHash>
#include <QCache>
#include <QIconEngine>
#include <QApplication>
#include <QLabel>

namespace UI {
namespace {
bool secondaryIcon(IconType type) {
    switch(type) {
    case IconType::Copy:case IconType::Save:case IconType::Folder:case IconType::ArchiveBox:
    case IconType::Image:case IconType::Camera:case IconType::CropPen:case IconType::Stack:
    case IconType::VideoPlay:case IconType::VideoCamera:case IconType::FilmReel:case IconType::Cube3D:
    case IconType::HistoryClock:case IconType::QueueDrawerDoc:return true;
    default:return false;
    }
}
struct PixmapSource {IconType type;int size;QString color;};
QHash<qint64,PixmapSource> labelSources;
QHash<qint64,bool> iconRoles;
QPixmap render(IconType type,int size,const QString& source) {
    const auto color=Theme::icon(QColor(source),secondaryIcon(type)).name();
    static QCache<QString,QPixmap> cache(16*1024);
    const auto key=QString("%1/%2/%3").arg(int(type)).arg(size).arg(color);
    if(auto* image=cache.object(key))return *image;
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
void VectorIcons::refreshThemeIcons() {
    for(auto* widget:QApplication::allWidgets()) {
        if(auto* label=qobject_cast<QLabel*>(widget)) {
            const auto old=label->pixmap();const auto found=labelSources.constFind(old.cacheKey());
            if(found!=labelSources.cend()) {const auto source=*found;auto image=getPixmap(source.type,source.size,source.color);image.setDevicePixelRatio(old.devicePixelRatio());label->setPixmap(image);}
        }
        widget->update();
    }
}
}