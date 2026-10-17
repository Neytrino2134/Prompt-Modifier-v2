#include "ImageInputService.h"
#include "canvas/ImageInputSliceGeometry.h"
#include "../core/assets/AssetStore.h"
#include <QImage>
#include <QBuffer>
#include <QFileInfo>
#include <QImageReader>
#include <QDir>
#include <QSaveFile>
#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonObject>
#include <QRegularExpression>
#include <cmath>
#include <algorithm>

namespace Services {
QString ImageInputService::assetPrefix(const Canvas::NodeEntity& node) {
    auto prefix=QString::fromStdString(node.getAssetName()).trimmed().left(96);
    prefix.replace(QRegularExpression("[\\s<>:\"/\\\\|?*\\x00-\\x1f]+"),"_");
    prefix.remove(QRegularExpression("[. ]+$"));
    return prefix.isEmpty()?QStringLiteral("Asset_Name"):prefix;
}
QString ImageInputService::archiveName(const Canvas::NodeEntity& node,int count) {
    const bool grid=node.getImageInputMode()==3||(node.getImageInputMode()==4&&node.getBatchSubMode()==1);
    return QString("%1_%2_%3x%4_%5.zip").arg(assetPrefix(node)).arg(count)
        .arg(grid?node.getGridCols():1).arg(grid?node.getGridRows():1)
        .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss"));
}
QString ImageInputService::namedFile(const Canvas::NodeEntity& node,const QString& path,const QString& root,int source,int frame,QString* error) {
    const QFileInfo info(path);
    const auto key=path+QString::number(info.size())+QString::number(info.lastModified().toMSecsSinceEpoch());
    const auto hash=QCryptographicHash::hash(key.toUtf8(),QCryptographicHash::Sha256).toHex();
    const auto dir=root+"/named/"+QString::fromLatin1(hash);
    const auto filename=QString("%1_%2_%3.%4").arg(assetPrefix(node)).arg(source,3,10,QChar('0'))
        .arg(frame,3,10,QChar('0')).arg(info.suffix().toLower());
    const auto target=dir+"/"+filename;
    if(QFileInfo::exists(target))return target;
    QFile input(path);QSaveFile output(target);
    if(!QDir().mkpath(dir)||!input.open(QIODevice::ReadOnly)||!output.open(QIODevice::WriteOnly)) {
        if(error)*error="Cannot prepare named image: "+filename;return {};
    }
    while(!input.atEnd()) {
        const auto bytes=input.read(1024*1024);
        if(bytes.isEmpty()||output.write(bytes)!=bytes.size()) {if(error)*error="Cannot copy image: "+filename;return {};}
    }
    if(!output.commit()){if(error)*error=output.errorString();return {};}
    return target;
}
ImageInputResult ImageInputService::prepare(const Canvas::NodeEntity &node, const QString &assetRoot) {
    ImageInputResult result;
    AssetStore assets(assetRoot);
    int sequence = 1;
    auto fail = [&](const QString &error) {
        result.frames.clear();
        result.error = error;
        return result;
    };
    const bool batch = node.getImageInputMode() == 4;
    const bool collection = batch || node.getImageInputMode() == 0 || node.getImageInputMode() == 1;
    auto files = collection ? node.getBatchFiles() : std::vector<std::string>{node.getImagePathA()};
    if (files.empty() && !node.getImagePathA().empty())
        files.push_back(node.getImagePathA());
    if (files.empty())
        return fail("No input images selected.");
    // One frozen settings copy per run, not one copy of the entire batch per source.
    auto config = node;
    for (size_t fileIndex = 0; fileIndex < files.size(); ++fileIndex) {
        const auto path = QString::fromStdString(files[fileIndex]);
        QImageReader reader(path);
        // Resolve references without allocating original pixel buffers. Consumers validate the
        // full stream when they actually decode it; routing validates the image header here.
        if (!reader.canRead() || !reader.size().isValid())
            return fail("Cannot decode input image: " + path);
        config.setSelectedBatchIndex(int(fileIndex));
        const int sourceIndex=collection?int(fileIndex)+1:node.getSelectedBatchIndex()+1;
        const int mode = batch ? (node.getBatchSubMode() == 0 ? 1 : 3) : node.getImageInputMode();
        const int start=result.frames.size();
        int frameIndex=0;
        const auto folder=QString("%1_%2_%3x%4").arg(assetPrefix(node)).arg(sourceIndex,3,10,QChar('0'))
            .arg(mode==3?config.getGridCols():1).arg(mode==3?config.getGridRows():1);
        auto append=[&](const QString& source,int ordinal) {
            const auto named=namedFile(node,source,assetRoot,sourceIndex,ordinal,&result.error);
            if(named.isEmpty())return false;
            result.frames.push_back({sequence++,named,batch?folder+"/"+QFileInfo(named).fileName():QFileInfo(named).fileName()});
            return true;
        };
        auto group=[&] {result.groups.append(QJsonObject{{"source",sourceIndex},{"start",start},{"count",int(result.frames.size())-start},{"name",folder}});};
        if (mode == 0) {
            if(!append(path,0))return fail(result.error);
            group();
            continue;
        }
        std::vector<std::pair<QRectF, QString>> rectangles;
        if (mode == 1)
            rectangles.push_back(
                {QRectF(config.getCropX(), config.getCropY(), config.getCropW(), config.getCropH()), "crop"});
        else if (mode == 2)
            rectangles = config.computeFrameSliceRects();
        else if (mode == 3)
            rectangles = config.computeGridSliceRects();
        else
            return fail("Unsupported input image mode.");
        const bool includeSource = mode >= 1 && node.isIncludeOriginal();
        const auto outputsForSource = int(rectangles.size()) + (includeSource ? 1 : 0);
        if (rectangles.size() > 1024 || result.frames.size() + outputsForSource > 4096)
            return fail("Image transform exceeds the 4096-output safety limit.");
        if (includeSource && !append(path,0))return fail(result.error);
        QImage source;
        for (const auto &[rect, label] : rectangles) {
            Q_UNUSED(label);
            if (!std::isfinite(rect.x()) || !std::isfinite(rect.y()) || !std::isfinite(rect.width()) ||
                !std::isfinite(rect.height()) || rect.width() <= 0 || rect.height() <= 0)
                return fail("Input crop/frame rectangle is invalid.");
            const auto bounds = rect.intersected(QRectF(0, 0, 1, 1));
            if (bounds.isEmpty())
                return fail("Input crop/frame is outside the image.");
            // Batch crop defaults cover the whole original. Preserve its file identity and
            // encoded bytes rather than generating an identical PNG for every connection/run.
            if (mode == 1 && bounds == QRectF(0, 0, 1, 1)) {
                if(!append(path,++frameIndex))return fail(result.error);
                continue;
            }
            if (source.isNull()) {
                source = reader.read();
                ++result.decodedSources;
                if (source.isNull())
                    return fail("Cannot decode input image: " + path);
            }
            const auto pixels=mode==3?Canvas::gridSlicePixels(config,bounds,source.size()):
                Canvas::imageSlicePixels(bounds,source.size());
            if(pixels.isEmpty())return fail("Gutter removes an entire cell; reduce its width.");
            QByteArray bytes;
            QBuffer buffer(&bytes);
            buffer.open(QIODevice::WriteOnly);
            if (!source.copy(pixels).save(&buffer, "PNG"))
                return fail("Cannot encode input image slice.");
            AssetRef asset;
            QString error;
            if (!assets.writeImage(bytes, &asset, &error))
                return fail(error);
            if(!append(asset.path,++frameIndex))return fail(result.error);
        }
        group();
    }
    if (result.frames.isEmpty())
        return fail("No input frames available.");
    return result;
}
} // namespace Services
