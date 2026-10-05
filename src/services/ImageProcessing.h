#pragma once
#include <QImage>
#include <QString>
#include "../core/execution/ImageRequest.h"
namespace Services {
class ImageProcessing {
public:
    static QImage fitAspect(const QImage& source,const QString& ratio,bool mask=false);
    static QImage cropLandscape169(const QImage& source);
    static bool saveResult(QImage image,const ImageRequest& request,const QString& path,QString* error);
};
}
