#pragma once
#include "core/execution/PortValue.h"
#include "core/text/DataReaderNodeState.h"
#include "canvas/CanvasScene.h"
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
        const bool bundle =
            object->contains("text") || object->contains("images") || object->contains("image");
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
            extra.remove("image");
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
// Passive projection reads existing outputs only. It never runs AI/providers or materializes crops.
inline PortValue snapshot(const Canvas::CanvasScene &scene, Canvas::EntityId id, const std::string &port,
                          std::set<Canvas::EntityId> visited = {}) {
    if (!visited.insert(id).second)
        return {};
    const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(scene.getEntity(id));
    if (!node)
        return {};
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
            state.text.clear();
            return state.images.empty() ? PortValue::images({}) : value(state);
        }
        return value(state);
    }
    const auto *socket = node->findPort(port);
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
    if (socket && socket->dataType == Canvas::PortDataType::Any && !paths.isEmpty() &&
        !node->getContentText().empty()) {
        State state;
        state.text = node->getContentText();
        for (const auto &path : paths)
            state.images.push_back(path.toStdString());
        return value(state);
    }
    if (!paths.isEmpty() || (socket && socket->dataType == Canvas::PortDataType::Image))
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
