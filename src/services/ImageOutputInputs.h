#pragma once
#include "DataReaderPayload.h"

namespace Services::ImageOutputInputs {
inline QStringList localImages(const Canvas::NodeEntity& node) {
    QStringList paths;
    for(const auto& value:QJsonDocument::fromJson(QByteArray::fromStdString(node.getProperty("output_reference_images","[]"))).array())paths<<value.toString();
    return paths;
}
inline bool hasPrompt(const Canvas::CanvasScene& scene,Canvas::EntityId id) {
    for(const auto& c:DataReaderPayload::inputs(scene,id))if(c->getToPortId()=="in_prompt")return true;
    return false;
}
inline Core::Text::DataReaderNodeState gather(const Canvas::CanvasScene& scene,const Canvas::NodeEntity& node) {
    Core::Text::DataReaderNodeState state;
    const bool live=node.getProperty("output_live_prompt","0")=="1";
    state.text=live?node.getProperty("output_local_prompt",""):node.getContentText();
    for(const auto& path:localImages(node))state.images.push_back(path.toStdString());
    for(const auto& c:DataReaderPayload::inputs(scene,node.getId())) {
        if(c->getToPortId()!="in_prompt" && c->getToPortId()!="in_image")continue;
        auto value=DataReaderPayload::snapshot(scene,c->getFromNodeId(),c->getFromPortId(),{node.getId()});
        DataReaderPayload::append(state,value);
    }
    return state;
}
inline bool sync(Canvas::CanvasScene& scene,Canvas::NodeEntity& node) {
    const auto version=node.getVersion();
    node.updatePortLayout();
    // Existing saved Image Output nodes gain the same reference socket as new nodes.
    if(!node.findPort("in_image"))node.addInputPort("in_image","Reference Images",Canvas::PortDataType::Image);
    const bool connected=hasPrompt(scene,node.getId());
    const bool wasLive=node.getProperty("output_live_prompt","0")=="1";
    if(connected && !wasLive)node.setProperty("output_local_prompt",node.getContentText());
    if(connected) {
        node.setProperty("output_live_prompt","1");
        node.setContentText(gather(scene,node).text);
    } else if(wasLive) {
        node.setContentText(node.getProperty("output_local_prompt",""));
        node.setProperty("output_live_prompt","0");
    }
    const auto state=gather(scene,node);QStringList paths;
    for(const auto& path:state.images)paths<<QString::fromStdString(path);
    node.setProperty("output_visible_references",QJsonDocument(QJsonArray::fromStringList(paths)).toJson(QJsonDocument::Compact).toStdString());
    return version!=node.getVersion();
}
}