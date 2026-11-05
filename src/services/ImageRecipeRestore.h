#pragma once
#include "canvas/NodeEntity.h"
#include <QJsonDocument>
#include <QJsonArray>
namespace Services {
inline void restoreImageRecipe(Canvas::NodeEntity& node,const QJsonObject& recipe){
    if(recipe.isEmpty() || recipe["schemaVersion"].toInt()!=1)return;
    auto property=[&](const char* key,const QString& value){node.setProperty(key,value.toStdString());};
    node.setProperty("history_request_recipe",QJsonDocument(recipe).toJson(QJsonDocument::Compact).toStdString());
    node.setContentText(recipe["prompt"].toString().toStdString());node.setModel(recipe["model"].toString().toStdString());
    node.setAspectRatio(recipe["aspectRatio"].toString("1:1").toStdString());node.setResolution(recipe["resolution"].toString("1K").toStdString());
    node.setQuality(recipe["quality"].toString("high").toStdString());node.setOutputFormat(recipe["outputFormat"].toString("png").toStdString());node.setAutoDownload(recipe["autoSave"].toBool());
    property("provider",recipe["provider"].toString("gemini"));
    property("editor_mask_path",recipe["maskPath"].toString());property("enable_aspect_ratio",recipe["fitImages"].toBool()?"1":"0");
    property("auto_crop_169",recipe["crop169"].toBool()?"1":"0");property("enable_outpainting",recipe["outpaint"].toBool()?"1":"0");property("outpainting_prompt",recipe["outpaintPrompt"].toString());
    auto paths=[](const QJsonArray& array){std::vector<std::string> result;for(const auto& p:array)if(p.isString())result.push_back(p.toString().toStdString());return result;};
    const auto roles=recipe["imageRoles"].toObject();auto a=paths(roles["a"].toArray());if(a.empty())a=paths(recipe["images"].toArray());
    if(!a.empty()){node.setEditorInputImages(a);node.setImagePathA(a.front());}auto b=paths(roles["b"].toArray());node.setEditorInputImagesB(b);if(!b.empty())node.setImagePathB(b.front());
    const auto options=recipe["providerOptions"].toObject();
    property("openai_complexity",options["complexity"].toString("high"));
    property("openai_svg_model",options["svgModel"].toString("gpt-6.1-sol"));
    property("comfy_server_url",options["serverUrl"].toString("http://127.0.0.1:8188"));
    property("comfy_workflow_json",QString::fromUtf8(QJsonDocument(options["workflow"].toObject()).toJson(QJsonDocument::Compact)));
    QStringList outputs;for(auto v:options["outputNodes"].toArray())outputs<<v.toString();property("comfy_output_nodes",outputs.join(','));
    property("comfy_use_workflow_prompt",options["useWorkflowPrompt"].toBool()?"true":"false");
    const auto binding=options["promptBinding"].toObject();property("comfy_prompt_binding_node",binding["nodeId"].toString());property("comfy_prompt_binding_input",binding["input"].toString());
    property("comfy_image_bindings",QString::fromUtf8(QJsonDocument(options["imageBindings"].toObject()).toJson(QJsonDocument::Compact)));
    // No execution IDs or resume tokens are restored into a newly created node.
}
}
