#pragma once
#include "core/execution/PortValue.h"
#include "core/text/DataReaderNodeState.h"
#include "canvas/CanvasScene.h"
#include "MediaFiles.h"
#include "canvas/ImageInputOutputSelection.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <set>
#include <algorithm>

namespace Services::DataReaderPayload {
using State = Core::Text::DataReaderNodeState;
inline void append(State &state, const PortValue &value) {
    auto text = [&](const QString &s) {
        if (s.isEmpty())
            return;
        if (!state.text.empty())
            state.text += '\n';
        state.text += s.toStdString();
    };
    if (value.isImages()) {
        for (const auto &path : value.imagePaths())
            if (!path.isEmpty())
                state.images.push_back(path.toStdString());
        return;
    }
    const auto &data = value.data();
    if (const auto *s = std::get_if<QString>(&data))
        text(*s);
    else if (const auto *n = std::get_if<qint64>(&data))
        text(QString::number(*n));
    else if (const auto *n = std::get_if<double>(&data))
        text(QString::number(*n, 'g', 17));
    else if (const auto *b = std::get_if<bool>(&data))
        text(*b ? "true" : "false");
    else if (const auto *object = std::get_if<QJsonObject>(&data)) {
        for(const auto& item:(*object)["media"].toArray())if(!item.toString().isEmpty())state.mediaFiles.push_back(item.toString().toStdString());
        if(!state.mediaFiles.empty()){state.mediaUrl=state.mediaFiles.front();state.mediaType=MediaFiles::audio(QString::fromStdString(state.mediaUrl))?"audio":"video";}
        const bool bundle =
            object->contains("text") || object->contains("images") || object->contains("image") || object->contains("media");
        if (bundle) {
            text((*object)["text"].toString());
            auto images = (*object)["images"].toArray();
            if ((*object)["image"].isString())
                images.append((*object)["image"]);
            for (const auto &item : images) {
                const auto path = item.isObject() ? item.toObject()["path"].toString() : item.toString();
                if (!path.isEmpty())
                    state.images.push_back(path.toStdString());
            }
            auto extra = *object;
            extra.remove("text");
            extra.remove("images");
            extra.remove("image");extra.remove("media");extra.remove("mediaType");
            if (!extra.isEmpty())
                text(QString::fromUtf8(QJsonDocument(extra).toJson(QJsonDocument::Indented)));
        } else
            text(QString::fromUtf8(QJsonDocument(*object).toJson(QJsonDocument::Indented)));
    } else if (const auto *mask = std::get_if<MaskValue>(&data)) {
        if (!mask->image.path.isEmpty())
            state.images.push_back(mask->image.path.toStdString());
        text("Mask source: " + mask->sourceAssetId);
    } else if (const auto *opaque = std::get_if<ComfyOpaqueValue>(&data)) {
        text(QString::fromUtf8(QJsonDocument(QJsonObject{{"regionId", opaque->regionId},
                                                         {"nodeId", opaque->nodeId},
                                                         {"type", opaque->type},
                                                         {"outputIndex", opaque->outputIndex}})
                                   .toJson(QJsonDocument::Indented)));
    }
}
inline PortValue value(const State &state) {
    if(!state.mediaFiles.empty()){QStringList media;for(const auto& p:state.mediaFiles)media<<QString::fromStdString(p);QJsonObject object{{"media",QJsonArray::fromStringList(media)},{"text",QString::fromStdString(state.text)}};QJsonArray images;for(const auto& p:state.images)images.append(QString::fromStdString(p));object["images"]=images;return PortValue::typed(object);}
    QStringList paths;
    for (const auto &path : state.images)
        paths << QString::fromStdString(path);
    if (paths.isEmpty())
        return PortValue(QString::fromStdString(state.text));
    if (state.text.empty())
        return PortValue::images(paths);
    return PortValue::typed(QJsonObject{{"text", QString::fromStdString(state.text)},
                                        {"images", QJsonArray::fromStringList(paths)}});
}
inline std::vector<std::shared_ptr<Canvas::ConnectionEntity>> inputs(const Canvas::CanvasScene &scene,
                                                                     Canvas::EntityId id) {
    auto links = scene.getConnectionsForNode(id);
    std::erase_if(links, [&](const auto &c) { return c->getToNodeId() != id; });
    std::sort(links.begin(), links.end(),
              [](const auto &a, const auto &b) { return a->getId() < b->getId(); });
    return links;
}
inline PortValue editorOutput(const Canvas::NodeEntity& node, const std::string& port) {
    QStringList paths;
    if (port == "out_history") {
        for (const auto& path : node.getEditorHistory()) {
            const auto file = QString::fromStdString(path);
            if (QFileInfo(file).isFile()) paths << file;
        }
        return PortValue::images(paths);
    }

    const auto& outputs = node.getEditorOutputImages();
    // A wire from the single-image port may remain connected after switching to sequence mode.
    if (port == "out_image" && !node.isSequenceMode()) {
        const auto& path = !outputs.empty() && !outputs.front().empty() ? outputs.front() : node.getOutputImagePath();
        if (!path.empty()) paths << QString::fromStdString(path);
    } else {
        for (const auto& path : outputs)
            if (!path.empty()) paths << QString::fromStdString(path);
        if (outputs.empty() && !node.getOutputImagePath().empty())
            paths << QString::fromStdString(node.getOutputImagePath());
    }
    return PortValue::images(paths);
}
// Passive projection reads existing outputs only. It never runs AI/providers or materializes crops.
inline PortValue snapshot(const Canvas::CanvasScene &scene, Canvas::EntityId id, const std::string &port,
                          std::set<Canvas::EntityId> visited = {}) {
    if (!visited.insert(id).second)
        return {};
    const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(id));
    if (!node)
        return {};
    if(node->getKind()==Canvas::NodeKind::ImageViewer&&port=="out_text")
        return PortValue(QJsonDocument::fromJson(QByteArray::fromStdString(node->getProperty("image_generation_metadata","{}"))).object()["prompt"].toString());
    if(node->getKind()==Canvas::NodeKind::MediaViewer){auto paths=MediaFiles::local(*node);for(const auto& link:inputs(scene,id)){State upstream;append(upstream,snapshot(scene,link->getFromNodeId(),link->getFromPortId(),visited));for(const auto& p:upstream.mediaFiles)paths<<QString::fromStdString(p);}if(node->getProperty("media_send_all","1")=="0"&&!paths.isEmpty()){const int selected=std::clamp(QString::fromStdString(node->getProperty("media_index","0")).toInt(),0,int(paths.size())-1);paths={paths[selected]};}QStringList filtered;for(const auto& path:paths)if(port=="out_media"||(port=="out_audio"&&MediaFiles::audio(path))||(port=="out_video"&&!MediaFiles::audio(path)))filtered<<path;return PortValue::media(filtered);}
    if (node->getKind() == Canvas::NodeKind::DataReader || node->getKind() == Canvas::NodeKind::RerouteDot) {
        const auto links = inputs(scene, id);
        State state;
        if (links.empty())
            state = State::fromNode(*node);
        else
            for (const auto &c : links)
                append(state, snapshot(scene, c->getFromNodeId(), c->getFromPortId(), visited));
        if (port == "out_text")
            return PortValue(QString::fromStdString(state.text));
        if (port == "out_images") {
            state.text.clear();state.mediaFiles.clear();state.mediaUrl.clear();
            return state.images.empty() ? PortValue::images({}) : value(state);
        }
        if(port=="out_audio"||port=="out_video"){QStringList paths;for(const auto& p:state.mediaFiles)if(MediaFiles::audio(QString::fromStdString(p))==(port=="out_audio"))paths<<QString::fromStdString(p);return PortValue::media(paths);}
        return value(state);
    }
    if(node->getKind()==Canvas::NodeKind::PromptProcessor){
        if(port=="out_image"){
            auto path=node->getProperty("prompt_processor_upstream_image","");
            if(path.empty())path=node->getProperty("prompt_processor_local_image","");
            return PortValue::images(path.empty()?QStringList{}:QStringList{QString::fromStdString(path)});
        }
        return PortValue(QString::fromStdString(node->getProperty("prompt","")));
    }
    const auto *socket = node->findPort(port);
    if (node->getKind() == Canvas::NodeKind::ImageEditor &&
        (port == "out_image" || port == "out_sequence" || port == "out_history"))
        return editorOutput(*node, port);
    if (port == "out_image" && node->findPort("out_images")) {
        const auto &path =
            node->getOutputImagePath().empty() ? node->getImagePathA() : node->getOutputImagePath();
        return path.empty() ? PortValue::images({}) : PortValue::images({QString::fromStdString(path)});
    }
    if (socket &&
        (socket->dataType == Canvas::PortDataType::Text || socket->dataType == Canvas::PortDataType::Prompt))
        return PortValue(QString::fromStdString(node->getContentText()));
    QStringList paths;
    if (node->getKind() == Canvas::NodeKind::ImageInput && node->getImageInputMode() == 0) {
        for (const auto &path : node->getBatchFiles())
            paths << QString::fromStdString(path);
        if (paths.isEmpty() && !node->getImagePathA().empty())
            paths << QString::fromStdString(node->getImagePathA());
    } else {
        for (const auto &path : node->getGeneratedSlicePaths())
            paths << QString::fromStdString(path);
        if (paths.isEmpty() && !node->getOutputImagePath().empty())
            paths << QString::fromStdString(node->getOutputImagePath());
        if (paths.isEmpty() && node->getKind() != Canvas::NodeKind::ImageInput &&
            !node->getImagePathA().empty())
            paths << QString::fromStdString(node->getImagePathA());
    }
    if(node->getKind()==Canvas::NodeKind::ImageInput&&node->getImageInputMode()!=0)
        paths.erase(std::remove_if(paths.begin(),paths.end(),[&](const QString& path){return !Canvas::ImageInputOutputSelection::enabled(*node,path.toStdString());}),paths.end());
    if (socket && socket->dataType == Canvas::PortDataType::Any && !paths.isEmpty() &&
        !node->getContentText().empty()) {
        State state;
        state.text = node->getContentText();
        for (const auto &path : paths)
            state.images.push_back(path.toStdString());
        if(port=="out_audio"||port=="out_video"){QStringList paths;for(const auto& p:state.mediaFiles)if(MediaFiles::audio(QString::fromStdString(p))==(port=="out_audio"))paths<<QString::fromStdString(p);return PortValue::media(paths);}
        return value(state);
    }
    if (!paths.isEmpty() || (socket && (socket->dataType == Canvas::PortDataType::Image || socket->dataType == Canvas::PortDataType::Svg)))
        return PortValue::images(paths);
    return PortValue(QString::fromStdString(node->getContentText()));
}
inline State connected(const Canvas::CanvasScene &scene, Canvas::EntityId reader) {
    State state;
    for (const auto &c : inputs(scene, reader))
        append(state, snapshot(scene, c->getFromNodeId(), c->getFromPortId(), {reader}));
    return state;
}
} // namespace Services::DataReaderPayload

