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
#include <QJsonDocument>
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
QString ImageInputService::archiveName(const Canvas::NodeEntity& node, int count, const QDateTime& exportedAt) {
    const bool grid=node.getImageInputMode()==3||(node.getImageInputMode()==4&&node.getBatchSubMode()==1);
    return QString("%1_%2_%3x%4_%5.zip").arg(assetPrefix(node)).arg(count)
        .arg(grid?node.getGridCols():1).arg(grid?node.getGridRows():1)
        .arg(exportedAt.toString("yyyy-MM-dd_HH-mm-ss"));
}
QString ImageInputService::manifestName(const Canvas::NodeEntity& node) {
    QString mode;
    switch (node.getImageInputMode()) {
    case 1: mode = "Crop"; break;
    case 2: mode = "Multiple_Frames"; break;
    case 3: mode = "MultiGrid"; break;
    case 4: mode = node.getBatchSubMode() == 1 ? "Batch_MultiGrid" : "Batch_Crop"; break;
    default: mode = "Original"; break;
    }
    return QStringLiteral("%1_%2_Manifest.json").arg(assetPrefix(node), mode);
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
    const int inputMode = node.getImageInputMode();
    const bool batch = inputMode == 4;
    const int mode = batch ? (node.getBatchSubMode() == 0 ? 1 : 3) : inputMode;
    const bool grouped = batch || mode == 2 || mode == 3;
    auto files = node.getBatchFiles();
    if (files.empty() && !node.getImagePathA().empty())
        files.push_back(node.getImagePathA());
    if (files.empty())
        return fail("No input images selected.");
    // Keep one settings copy for per-source settings in grid and batch modes.
    auto config = node;
    const auto prefix = assetPrefix(node);
    const auto folderFor = [&](int source) {
        const auto base = QStringLiteral("%1_%2").arg(prefix).arg(source, 3, 10, QChar('0'));
        if (mode == 2)
            return base + QStringLiteral("_Frames");
        return base + QStringLiteral("_%1x%2")
            .arg(mode == 3 ? config.getGridCols() : 1).arg(mode == 3 ? config.getGridRows() : 1);
    };
    const auto archivePath = [&](const QString& folder, const QString& path) {
        const auto name = QFileInfo(path).fileName();
        return grouped ? folder + "/" + name : name;
    };
    // Inclusion changes select existing assets; they do not invalidate crop/grid results.
    const auto cachedGroups=QJsonDocument::fromJson(QByteArray::fromStdString(node.getProperty("input_result_groups","[]"))).array();
    const auto& cachedPaths=node.getGeneratedSlicePaths();
    bool reusable=!cachedPaths.empty()&&cachedGroups.size()==qsizetype(files.size())&&
        node.getProperty("input_prepared_revision","")==node.getProperty("input_revision","0")&&
        node.getProperty("input_prepared_mode",std::to_string(node.getImageInputMode()))==std::to_string(node.getImageInputMode());
    int covered=0;
    int sourceIndex=0;
    for(const auto& value:cachedGroups) {
        const auto group=value.toObject();const int start=group["start"].toInt(-1),count=group["count"].toInt(-1);
        config.setSelectedBatchIndex(sourceIndex++);
        if(group["source"].toInt()!=sourceIndex||group["name"].toString()!=folderFor(sourceIndex)||
            start!=covered||count<0||start+count>int(cachedPaths.size()))reusable=false;
        covered+=std::max(0,count);
    }
    reusable=reusable&&covered==int(cachedPaths.size());
    for(const auto& path:cachedPaths)if(!QFileInfo::exists(QString::fromStdString(path)))reusable=false;
    if(reusable) {
        for(const auto& value:cachedGroups) {
            auto group=value.toObject();const int start=group["start"].toInt(),count=group["count"].toInt();
            const int source=group["source"].toInt();const auto folder=group["name"].toString();
            const int nextStart=result.frames.size();
            auto append=[&](const QString& path) {
                result.frames.push_back({sequence++,path,archivePath(folder,path)});
            };
            if(node.isIncludeOriginal()&&mode!=0) {
                const auto original=namedFile(node,QString::fromStdString(files[source-1]),assetRoot,source,0,&result.error);
                if(original.isEmpty())return fail(result.error);
                append(original);
            }
            for(int i=start;i<start+count;++i) {
                const auto path=QString::fromStdString(cachedPaths[i]);
                if(node.getImageInputMode()==0||!QFileInfo(path).completeBaseName().endsWith("_000"))append(path);
            }
            group["start"]=nextStart;group["count"]=int(result.frames.size())-nextStart;
            result.groups.append(group);
        }
        return result;
    }
    for (size_t fileIndex = 0; fileIndex < files.size(); ++fileIndex) {
        const auto path = QString::fromStdString(files[fileIndex]);
        QImageReader reader(path);
        // Resolve references without allocating original pixel buffers. Consumers validate the
        // full stream when they actually decode it; routing validates the image header here.
        if (!reader.canRead() || !reader.size().isValid())
            return fail("Cannot decode input image: " + path);
        config.setSelectedBatchIndex(int(fileIndex));
        const int sourceIndex=int(fileIndex)+1;
        const int start=result.frames.size();
        int frameIndex=0;
        const auto folder=folderFor(sourceIndex);
        auto append=[&](const QString& source,int ordinal) {
            const auto named=namedFile(node,source,assetRoot,sourceIndex,ordinal,&result.error);
            if(named.isEmpty())return false;
            result.frames.push_back({sequence++,named,archivePath(folder,named)});
            return true;
        };
        auto group=[&] {result.groups.append(QJsonObject{{"source",sourceIndex},{"start",start},{"count",int(result.frames.size())-start},{"name",folder}});};
        if (mode == 0) {
            if(!append(path,0))return fail(result.error);
            group();
            continue;
        }
        std::vector<std::pair<QRectF, QString>> rectangles;
        std::vector<std::vector<QPointF>> polygons; // N-gon of each rectangle (frames mode only)
        if (mode == 1)
            rectangles.push_back(
                {QRectF(config.getCropX(), config.getCropY(), config.getCropW(), config.getCropH()), "crop"});
        else if (mode == 2) {
            rectangles = config.computeFrameSliceRects();
            polygons = config.computeFrameSlicePolygons();
        }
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
        for (size_t rectIndex = 0; rectIndex < rectangles.size(); ++rectIndex) {
            const auto &rect = rectangles[rectIndex].first;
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
            auto slice = source.copy(pixels);
            if (mode == 2 && rectIndex < polygons.size() && !polygons[rectIndex].empty())
                Canvas::fillOutsidePolygon(slice, polygons[rectIndex], pixels, source.size());
            if (!slice.save(&buffer, "PNG"))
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
