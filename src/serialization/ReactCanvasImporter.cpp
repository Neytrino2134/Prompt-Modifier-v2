#include "SceneSerializerSupport.h"
#include "core/text/NoteNodeState.h"

namespace Serialization {

bool SceneSerializer::importReactCanvas(const QJsonObject &root, Canvas::CanvasScene &outScene,
                                        Canvas::CanvasCamera &outCamera, QSizeF viewportSize) {
    if (!root["nodes"].isArray() || (root.contains("connections") && !root["connections"].isArray()))
        return false;
    Canvas::CanvasScene staging;
    Canvas::CanvasCamera camera;
    if (root.contains("viewTransform")) {
        if (!root["viewTransform"].isObject())
            return false;
        const auto vt = root["viewTransform"].toObject();
        const double scale = vt["scale"].toDouble(1);
        const auto tr = vt["translate"].toObject();
        const double x = tr["x"].toDouble(0), y = tr["y"].toDouble(0);
        if (!std::isfinite(scale) || scale <= 0 || !std::isfinite(x) || !std::isfinite(y))
            return false;
        camera.setZoom(float(scale));
        camera.setPosition(float((viewportSize.width() * 0.5 - x) / scale),
                           float((viewportSize.height() * 0.5 - y) / scale));
    }
    bool assetsOk = true;
    auto imagePath = [&](QString source) {
        if (source.startsWith("file:"))
            return QUrl(source).toLocalFile();
        if (!source.startsWith("data:image/"))
            return source;
        const int comma = source.indexOf(',');
        if (comma < 0 || !source.left(comma).endsWith(";base64") || source.size() > 90 * 1024 * 1024) {
            assetsOk = false;
            return QString{};
        }
        const auto encoded = source.mid(comma + 1).toLatin1();
        const auto bytes = QByteArray::fromBase64(encoded);
        const auto image = QImage::fromData(bytes);
        if (image.isNull()) {
            assetsOk = false;
            return QString{};
        }
        const auto folder =
            QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/imported-assets";
        const auto path =
            folder + "/" +
            QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()) + ".png";
        if (QFile::exists(path))
            return path;
        QDir().mkpath(folder);
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || !image.save(&file, "PNG") || !file.commit()) {
            assetsOk = false;
            return QString{};
        }
        return path;
    };
    QHash<QString, std::shared_ptr<Canvas::NodeEntity>> nodes;
    const auto array = root["nodes"].toArray();
    if (array.size() > 10000)
        return false;
    for (const auto &value : array) {
        if (!value.isObject())
            return false;
        const auto o = value.toObject();
        const auto id = o["id"].toString();
        if (id.isEmpty() || nodes.contains(id) || !o["type"].isString() || !o["position"].isObject())
            return false;
        const auto position = o["position"].toObject();
        const double x = position["x"].toDouble(), y = position["y"].toDouble();
        const double w = o["width"].toDouble(300), h = o["height"].toDouble(200);
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h) || w <= 0 ||
            h <= 0 || w > 16384 || h > 16384)
            return false;
        const auto kind = mapReactTypeToNodeKind(o["type"].toString());
        auto n = Canvas::NodeFactory::createNode(kind, staging.generateId(), float(x), float(y));
        if (!n)
            return false;
        if (o["title"].isString())
            n->setTitle(o["title"].toString().toStdString());
        n->setBounds(kind == Canvas::NodeKind::RerouteDot
                         ? Canvas::Rect{float(x), float(y), 80.0f, 40.0f}
                         : Canvas::Rect{float(x), float(y), float(w), float(h)});
        n->setCollapsed(kind != Canvas::NodeKind::RerouteDot &&
                        o["isCollapsed"].toBool(o["collapsed"].toBool()));
        n->setPinned(o["isPinned"].toBool(o["pinned"].toBool()));
        n->setHeaderHidden(kind != Canvas::NodeKind::RerouteDot && o["headerHidden"].toBool(false));
        // The React canvas keeps the docked size on the node and the canvas size in dockState.original.
        const auto dockState = o["dockState"].toObject();
        const auto dock = Canvas::NodeHosting::slotFromKey(dockState["mode"].toString());
        if (kind != Canvas::NodeKind::RerouteDot && (dock != Canvas::DockSlot::None || o["isDetachedWindow"].toBool())) {
            const auto original = dockState["original"].toObject();
            n->setHosting(dock, dock == Canvas::DockSlot::None,
                          {float(x), float(y), float(original["width"].toDouble(w)), float(original["height"].toDouble(h))});
        }
        n->setProperty("react_original_id", id.toStdString());
        n->setProperty("react_original_node", QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString());
        const auto text = o["value"].toString();
        n->setContentText(text.toStdString());
        auto vo = QJsonDocument::fromJson(text.toUtf8()).object();
        // JSON typed into Text Input is user text, not a node configuration envelope.
        if (kind != Canvas::NodeKind::TextInput && !vo.isEmpty()) {
            if (vo["prompt"].isString())
                n->setContentText(vo["prompt"].toString().toStdString());
            else if (vo["text"].isString())
                n->setContentText(vo["text"].toString().toStdString());
            auto strings = [&](const QString &key) {
                std::vector<std::string> result;
                int index = 0;
                const auto cache = root["fullSizeImageCache"].toObject()[id].toObject();
                for (const auto &v : vo[key].toArray()) {
                    const int frame = key == "inputImagesB"      ? 2001 + index
                                      : key == "sequenceOutputs" ? 1000 + index
                                                                 : 1 + index;
                    const auto original = cache[QString::number(frame)].toString();
                    result.push_back(
                        imagePath(original.isEmpty()
                                      ? (v.isObject() ? v.toObject()["thumbnail"].toString() : v.toString())
                                      : original)
                            .toStdString());
                    ++index;
                }
                return result;
            };
            if (kind == Canvas::NodeKind::ImageEditor) {
                n->setEditorInputImages(strings("inputImages"));
                n->setEditorInputImagesB(strings("inputImagesB"));
                n->setEditorOutputImages(strings("sequenceOutputs"));
                if (vo["outputImage"].isString()) {
                    const auto original =
                        root["fullSizeImageCache"].toObject()[id].toObject()["0"].toString();
                    n->setOutputImagePath(
                        imagePath(original.isEmpty() ? vo["outputImage"].toString() : original)
                            .toStdString());
                }
                n->setSequenceMode(vo["isSequenceMode"].toBool());
                n->setSequentialCombinationMode(vo["isSequentialCombinationMode"].toBool());
                n->setSequentialPromptMode(vo["isSequentialPromptMode"].toBool());
                n->setSequentialEditingWithPrompts(vo["isSequentialEditingWithPrompts"].toBool());
                n->setProperty("editor_frame_prompts", QJsonDocument(vo["framePrompts"].toObject())
                                                           .toJson(QJsonDocument::Compact)
                                                           .toStdString());
                n->setProperty("editor_create_zip", vo["createZip"].toBool() ? "1" : "0");
                for (const auto &pair : std::initializer_list<std::pair<const char *, const char *>>{
                         {"enableAspectRatio", "enable_aspect_ratio"},
                         {"enableOutpainting", "enable_outpainting"},
                         {"autoCrop169", "auto_crop_169"}})
                    n->setProperty(pair.second, vo[pair.first].toBool() ? "1" : "0");
                if (vo["outpaintingPrompt"].isString())
                    n->setProperty("outpainting_prompt", vo["outpaintingPrompt"].toString().toStdString());
                for (const auto &key :
                     {QString("checkedInputIndices"), QString("checkedSequenceOutputIndices")})
                    if (vo[key].isArray()) {
                        QSet<int> checked;
                        for (const auto &index : vo[key].toArray())
                            checked.insert(index.toInt(-1));
                        for (int i = 0; i < 64; ++i)
                            if (key == "checkedInputIndices")
                                n->setEditorInputChecked(i, checked.contains(i));
                            else
                                n->setEditorOutputChecked(i, checked.contains(i));
                    }
            }
            if (kind == Canvas::NodeKind::ThreeDGenerator) {
                const auto views = vo["multiview"].toObject();
                for (const auto &view :
                     {QString("front"), QString("left"), QString("back"), QString("right")})
                    if (views[view].isString())
                        n->setProperty(("threed_" + view + "_path").toStdString(),
                                       imagePath(views[view].toString()).toStdString());
                if (vo["image"].isString() && !vo["image"].toString().isEmpty())
                    n->setImagePathA(imagePath(vo["image"].toString()).toStdString());
                for (const auto &pair : std::initializer_list<std::pair<const char *, const char *>>{
                         {"mode", "threed_mode"},
                         {"modelVersion", "threed_model_version"},
                         {"textureQuality", "threed_texture_quality"},
                         {"textureAlignment", "threed_texture_alignment"},
                         {"modelUrl", "threed_model_url"},
                         {"taskId", "threed_task_id"},
                         {"modelBg", "threed_background"}})
                    if (vo[pair.first].isString())
                        n->setProperty(pair.second, vo[pair.first].toString().toStdString());
                for (const auto &pair : std::initializer_list<std::pair<const char *, const char *>>{
                         {"texture", "threed_texture"},
                         {"pbr", "threed_pbr"},
                         {"quadMesh", "threed_quad_mesh"},
                         {"isBatchMode", "threed_batch_mode"}})
                    if (vo[pair.first].isBool())
                        n->setProperty(pair.second, vo[pair.first].toBool() ? "true" : "false");
                for (const auto &pair : std::initializer_list<std::pair<const char *, const char *>>{
                         {"faceLimit", "threed_face_limit"},
                         {"modelSeed", "threed_model_seed"},
                         {"textureSeed", "threed_texture_seed"}})
                    if (vo[pair.first].isDouble())
                        n->setProperty(pair.second, std::to_string(vo[pair.first].toInt()));
                if (vo["renderedImageUrl"].isString())
                    n->setOutputImagePath(imagePath(vo["renderedImageUrl"].toString()).toStdString());
                const auto status = vo["status"].toString("idle");
                n->setProperty("threed_status",
                               (status == "running" || status == "queued" || status == "uploading"
                                    ? QString("interrupted")
                                    : status)
                                   .toStdString());
            }
            if (kind == Canvas::NodeKind::ThreeDViewer) {
                if (vo["modelUrl"].isString())
                    n->setProperty("threed_model_url", vo["modelUrl"].toString().toStdString());
                if (vo["fileName"].isString())
                    n->setProperty("threed_file_name", vo["fileName"].toString().toStdString());
                if (vo["modelBg"].isString())
                    n->setProperty("threed_bg", vo["modelBg"].toString().toStdString());
                if (vo["autoRotate"].isBool())
                    n->setProperty("threed_auto_rotate", vo["autoRotate"].toBool() ? "true" : "false");
                if (vo["wireframe"].isBool())
                    n->setProperty("threed_wireframe", vo["wireframe"].toBool() ? "true" : "false");
                if (vo["rotationSpeed"].isDouble())
                    n->setProperty("threed_rotation_speed", std::to_string(vo["rotationSpeed"].toDouble()));
                if (vo["exposure"].isDouble())
                    n->setProperty("threed_exposure", std::to_string(vo["exposure"].toDouble()));
                if (vo["environment"].isString())
                    n->setProperty("threed_environment", vo["environment"].toString().toStdString());
                if (vo["snapshotUrl"].isString())
                    n->setOutputImagePath(imagePath(vo["snapshotUrl"].toString()).toStdString());
            }
            if (kind == Canvas::NodeKind::BatchPrepare) {
                Core::Batch::BatchPrepareNodeState state = Core::Batch::BatchPrepareNodeState::fromJson(vo);
                for (auto &path : state.inputImages)
                    path = imagePath(path);
                for (auto &path : state.slicedImages)
                    path = imagePath(path);
                auto decodeViews = [&](Core::Batch::BatchPrepareViews &views) {
                    for (const auto &key :
                         {QString("front"), QString("back"), QString("left"), QString("right")})
                        views.setView(key, imagePath(views.getView(key)));
                };
                decodeViews(state.activeViews);
                state.isBatchRunning = false;
                for (auto &pack : state.packs) {
                    decodeViews(pack.views);
                    pack.thumbnailUrl = imagePath(pack.thumbnailUrl);
                    pack.renderedImageUrl = imagePath(pack.renderedImageUrl);
                    if (pack.status == "running" || pack.status == "uploading")
                        pack.status = "interrupted";
                }
                state.saveToNode(*n);
            }
            if (kind == Canvas::NodeKind::ImageInput) {
                const auto mode = vo["mode"].toString("full");
                n->setImageInputMode((mode == "crop" || mode == "single") ? 1
                                     : mode == "frames"                   ? 2
                                     : mode == "grid"                     ? 3
                                     : mode == "batch"                    ? 4
                                                                          : 0);
                const auto crop = vo["cropRect"].toObject();
                if (!crop.isEmpty())
                    n->setCropBounds(float(crop["x"].toDouble()), float(crop["y"].toDouble()),
                                     float(crop["width"].toDouble(1)), float(crop["height"].toDouble(1)));
                auto applyGrid = [&](const QJsonObject &grid) {
                    if (grid.isEmpty())
                        return;
                    n->setGridRows(grid["rows"].toInt(1));
                    n->setGridCols(grid["cols"].toInt(2));
                    const auto bounds = grid["bounds"].toObject();
                    if (!bounds.isEmpty())
                        n->setCropBounds(float(bounds["x"].toDouble()), float(bounds["y"].toDouble()),
                                         float(bounds["width"].toDouble(1)),
                                         float(bounds["height"].toDouble(1)));
                    n->setBorderThicknessEnabled(grid["enableBorder"].toBool());
                    n->setCustomDividersEnabled(grid["customDividers"].toBool());
                    n->setImageInputSetting("grid_border_width",
                                            std::to_string(grid["borderWidth"].toInt(2)));
                    n->setImageInputSetting("grid_border_mode",
                                            grid["borderMode"].toString("inner").toStdString());
                    for (const auto &[source, target] : std::vector<std::pair<QString, std::string>>{
                             {"colDividers", "grid_col_dividers"}, {"rowDividers", "grid_row_dividers"}})
                        n->setImageInputSetting(target, QJsonDocument(grid[source].toArray())
                                                            .toJson(QJsonDocument::Compact)
                                                            .toStdString());
                };
                applyGrid(vo["grid"].toObject());
                if (n->getImageInputMode() == 1 && !crop.isEmpty())
                    n->setCropBounds(float(crop["x"].toDouble()), float(crop["y"].toDouble()),
                                     float(crop["width"].toDouble(1)), float(crop["height"].toDouble(1)));
                const auto batchConfig = vo["batchConfig"].toObject();
                n->setBatchSubMode(batchConfig["subMode"].toString("grid") == "crop" ? 0 : 1);
                n->setIncludeOriginal(batchConfig["includeOriginal"].toBool(true));
                if (batchConfig["assetName"].isString())
                    n->setAssetName(batchConfig["assetName"].toString().toStdString());
                std::vector<std::string> files;
                for (const auto &file : vo["batchFiles"].toArray()) {
                    const auto path = imagePath(file.toObject()["dataUrl"].toString());
                    if (!path.isEmpty())
                        files.push_back(path.toStdString());
                }
                n->setBatchFiles(files);
                n->setIndividualGridSettings(batchConfig["individualGridSettings"].toBool());
                int index = 0;
                for (const auto &file : vo["batchFiles"].toArray()) {
                    if (index >= int(files.size()))
                        break;
                    n->setSelectedBatchIndex(index++);
                    const auto item = file.toObject();
                    if (n->isIndividualGridSettings()) {
                        applyGrid(item["gridConfig"].toObject());
                        const auto rect = item["cropRect"].toObject();
                        if (!rect.isEmpty())
                            n->setCropBounds(float(rect["x"].toDouble()), float(rect["y"].toDouble()),
                                             float(rect["width"].toDouble(1)),
                                             float(rect["height"].toDouble(1)));
                    }
                }
                n->setSelectedBatchIndex(0);
                const auto frameConfig = vo["framesConfig"].toObject();
                if (frameConfig["frames"].isArray()) {
                    std::vector<QRectF> frames;
                    for (const auto &frame : frameConfig["frames"].toArray()) {
                        const auto rect = frame.toObject()["rect"].toObject();
                        frames.emplace_back(rect["x"].toDouble(), rect["y"].toDouble(),
                                            rect["width"].toDouble(1), rect["height"].toDouble(1));
                    }
                    n->setFrames(frames);
                    n->setSelectedFrameIndex(std::clamp(frameConfig["selectedFrameIndex"].toInt(), 0,
                                                        std::max(0, int(frames.size()) - 1)));
                    n->setIncludeOriginal(frameConfig["includeOriginal"].toBool(true));
                }
            }
            if (kind == Canvas::NodeKind::Translator && vo["inputText"].isString())
                n->setContentText(vo["inputText"].toString().toStdString());
            if (vo["targetLanguage"].isString())
                n->setProperty("target_language", vo["targetLanguage"].toString().toStdString());
            if (vo["instructions"].isString())
                n->setProperty("instructions", vo["instructions"].toString().toStdString());
            if (vo.contains("softPrompt"))
                n->setProperty("soft_prompt", vo["softPrompt"].toBool() ? "true" : "false");
            if (vo["filePath"].isString())
                n->setProperty("file_path", vo["filePath"].toString().toStdString());
            if (vo["image"].isString())
                n->setImagePathA(imagePath(vo["image"].toString()).toStdString());
        }
        if (kind == Canvas::NodeKind::ImageInput || kind == Canvas::NodeKind::ImageOutput) {
            if (text.startsWith("data:image/") || text.startsWith("file:"))
                n->setImagePathA(imagePath(text).toStdString());
        }
        if (!n->getEditorInputImages().empty())
            n->setImagePathA(n->getEditorInputImages().front());
        if (!n->getEditorInputImagesB().empty())
            n->setImagePathB(n->getEditorInputImagesB().front());
        for (const auto &key : {QString("model"), QString("aspectRatio"), QString("resolution")}) {
            const auto field = o[key].isString() ? o[key] : vo[key];
            if (!field.isString())
                continue;
            if (key == "model")
                n->setModel(field.toString().toStdString());
            else if (key == "aspectRatio")
                n->setAspectRatio(field.toString().toStdString());
            else
                n->setResolution(field.toString().toStdString());
        }
        n->setAutoDownload(o["autoSaveImages"].toBool(
            o["autoDownload"].toBool(vo["autoSaveImages"].toBool(vo["autoDownload"].toBool()))));
        n->setBatchApiMode(o["useBatch"].toBool(vo["useBatch"].toBool()));
        if(n->getKind()==Canvas::NodeKind::Note)Core::Text::NoteNodeState::fromNode(*n).saveToNode(*n);
        nodes.insert(id, n);
        staging.addEntity(n);
    }
    auto resolvePort = [](const std::shared_ptr<Canvas::NodeEntity> &node, QString handle, bool output) {
        const auto &ports = output ? node->getOutputPorts() : node->getInputPorts();
        for (const auto &p : ports)
            if (p.id == handle.toStdString())
                return p.id;
        if (handle.isEmpty() && !ports.empty())
            return ports.front().id;
        QString mapped;
        if (output) {
            if (handle == "image" || handle == "all_images")
                mapped = node->getKind() == Canvas::NodeKind::BatchPrepare
                             ? (handle == "all_images" ? "out_images" : "out_image")
                             : "out_image";
            else if (handle == "text")
                mapped = node->getKind() == Canvas::NodeKind::ThreeDGenerator ? "out_mesh"
                         : node->getKind() == Canvas::NodeKind::PromptProcessor ? "out_prompt" : "out_text";
            else if (handle == "model" || handle == "mesh" || handle == "glb")
                mapped = node->getKind() == Canvas::NodeKind::ThreeDViewer ? "out_model" : "out_mesh";
            else if (handle == "snapshot")
                mapped = "out_snapshot";
            else if (handle == "front" || handle == "back" || handle == "left" || handle == "right")
                mapped = "out_" + handle;
            else if (handle == "multiview" || handle == "views")
                mapped = "out_multiview";
            else if (handle == "zip")
                mapped = "out_zip";
        } else {
            if (node->getKind() == Canvas::NodeKind::ThreeDGenerator && handle == "image")
                mapped = "in_front";
            else if (node->getKind() == Canvas::NodeKind::PromptProcessor && handle == "image")
                mapped = "in_image";
            else if (node->getKind() == Canvas::NodeKind::BatchPrepare &&
                     (handle == "images" || handle == "batch"))
                mapped = "in_images";
            else if (node->getKind() == Canvas::NodeKind::BatchPrepare && handle == "image")
                mapped = "in_image";
            else if (node->getKind() == Canvas::NodeKind::ThreeDViewer &&
                     (handle == "model" || handle == "mesh" || handle == "glb" || handle == "input"))
                mapped = "in_model";
            else if (node->getKind() == Canvas::NodeKind::ThreeDViewer &&
                     (handle == "url" || handle == "path" || handle == "text"))
                mapped = "in_url";
            else if (handle == "image" || handle == "image_a" || handle == "input_a")
                mapped = "in_image_a";
            else if (handle == "image_b" || handle == "input_b")
                mapped = "in_image_b";
            else if (handle == "text" || handle == "prompt")
                mapped = "in_prompt";
            else if (handle == "front" || handle == "left" || handle == "back" || handle == "right")
                mapped = "in_" + handle;
        }
        for (const auto &p : ports)
            if (p.id == mapped.toStdString())
                return p.id;
        // Preserve unsupported/dynamic handle identity instead of silently connecting another output.
        const auto type =
            (handle.contains("model") || handle.contains("mesh") || handle.contains("glb"))
                ? Canvas::PortDataType::Model3D
                : ((handle.contains("image") || handle.contains("render")) ? Canvas::PortDataType::Image
                                                                           : Canvas::PortDataType::Text);
        auto id =
            handle.isEmpty() ? std::string(output ? "react_output" : "react_input") : handle.toStdString();
        if (output)
            node->addOutputPort(id, id, type);
        else
            node->addInputPort(id, id, type);
        return id;
    };
    for (const auto &value : root["connections"].toArray()) {
        if (!value.isObject())
            return false;
        const auto c = value.toObject();
        auto from = nodes.value(c["fromNodeId"].toString()), to = nodes.value(c["toNodeId"].toString());
        if (!from || !to)
            return false;
        const auto fp = resolvePort(from, c["fromHandleId"].toString(), true),
                   tp = resolvePort(to, c["toHandleId"].toString(), false);
        const auto *port = from->findPort(fp);
        if (!port)
            return false;
        staging.addConnection(from->getId(), fp, to->getId(), tp, port->dataType);
    }
    std::vector<Canvas::NodeGroup> groups;
    for (const auto &value : root["groups"].toArray()) {
        const auto g = value.toObject();
        Canvas::NodeGroup group;
        group.id = groups.size() + 1;
        group.title = g["title"].toString().toStdString();
        for (const auto &member : g["nodeIds"].toArray())
            if (auto node = nodes.value(member.toString()))
                group.members.push_back(node->getId());
        if (!group.members.empty())
            groups.push_back(std::move(group));
    }
    staging.setGroups(std::move(groups));
    // Commit only after every node/edge passed validation. Keep future/unsupported source data.
    if (!array.isEmpty()) {
        auto context = root;
        context.remove("nodes");
        context.remove("connections");
        nodes.value(array.first().toObject()["id"].toString())
            ->setProperty("react_import_context",
                          QJsonDocument(context).toJson(QJsonDocument::Compact).toStdString());
    }
    if (!assetsOk)
        return false;
    const auto native = serializeToByteArray(staging, camera);
    return deserializeFromByteArray(native, outScene, outCamera);
}

} // namespace Serialization
