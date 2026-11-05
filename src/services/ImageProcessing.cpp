#include "services/StoragePaths.h"
#include "ImageProcessing.h"
#include "LogService.h"
#include <QPainter>
#include <QSaveFile>
#include <QStandardPaths>
#include <QFileInfo>
#include <QDir>
#include <QFile>
#include <cmath>
#include <QJsonDocument>
namespace Services {
QImage ImageProcessing::fitAspect(const QImage& image,const QString& ratio,bool mask) {
    if(image.isNull() || ratio.compare("Auto",Qt::CaseInsensitive)==0)return image;
    const auto parts=ratio.split(':');bool a=false,b=false;
    const double w=parts.value(0).toDouble(&a),h=parts.value(1).toDouble(&b);
    if(!a || !b || w<=0 || h<=0 || w/h<0.1 || w/h>10)return {};
    const double target=w/h,current=double(image.width())/image.height();
    if(std::abs(target-current)<0.01)return image;
    const int width=current>target?image.width():int(image.height()*target);
    const int height=current>target?int(image.width()/target):image.height();
    if(qint64(width)*height>64000000)return {};
    QImage result(width,height,QImage::Format_ARGB32_Premultiplied);result.fill(Qt::white);
    QPainter painter(&result);painter.drawImage((width-image.width())/2,(height-image.height())/2,image);
    Q_UNUSED(mask);return result;
}
QImage ImageProcessing::cropLandscape169(const QImage& image) {
    if(image.isNull())return image;
    const double ratio=double(image.width())/image.height(),target=16.0/9.0;
    if(ratio<1.2 || std::abs(ratio-target)<0.02)return image;
    const int width=ratio>target?int(image.height()*target):image.width();
    const int height=ratio>target?image.height():int(image.width()/target);
    return image.copy((image.width()-width)/2,(image.height()-height)/2,width,height);
}
bool ImageProcessing::saveResult(QImage image,const ImageRequest& request,const QString& path,QString* error) {
    if(error)error->clear();
    if(request.crop169)image=cropLandscape169(image);
    image.setText("prompt",request.prompt);image.setText("model",request.model);
    image.setText("aspectRatio",request.aspectRatio);image.setText("resolution",request.resolution);
    image.setText("quality",request.quality);
    image.setText("PromptModifier",QString::fromUtf8(QJsonDocument(request.recipe()).toJson(QJsonDocument::Compact)));
    image.setText("frame",QString::number(request.frame+1));
    QSaveFile file(path);
    const auto format=request.outputFormat.trimmed().toLower();
    if(format!="png" && format!="jpeg" && format!="jpg" && format!="webp") {
        if(error)*error="Unsupported output format: "+format;return false;
    }
    const int quality=request.quality=="low"?70:request.quality=="standard"?85:request.quality=="ultra"?100:95;
    if(image.isNull() || !file.open(QIODevice::WriteOnly) || !image.save(&file,format.toLatin1().constData(),quality) || !file.commit()) {
        if(error)*error="Cannot save generated image: "+file.errorString();return false;
    }
    if(request.autoSave) {
        QString exportError;
        if (Services::StoragePaths::copyFile(path, Services::StoragePaths::Category::Images, &exportError, "Image").isEmpty())
            LogService::instance().logWarning("Images", "Image saved; automatic export failed: " + exportError);
    }
    return true;
}
}
