#include "ComfyWorkflow.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QSet>
#include <QHash>
#include <functional>
#include <cmath>
#include <QRegularExpression>

namespace Services {
namespace { bool fail(QString* error, const QString& text) { if(error)*error=text; return false; } }
bool ComfyWorkflow::parseApi(const QByteArray& bytes,QJsonObject* graph,QString* error) {
    if(!graph)return fail(error,"Missing workflow destination.");
    QJsonParseError parse; auto doc=QJsonDocument::fromJson(bytes,&parse);
    if(parse.error!=QJsonParseError::NoError || !doc.isObject())return fail(error,"Invalid workflow JSON: "+parse.errorString());
    auto object=doc.object();
    if(object.contains("nodes") || object.contains("links") || object.contains("definitions"))
        return fail(error,"This is an editor workflow. Export API format from ComfyUI; UI conversion is not yet available.");
    if(!validate(object,error))return false;
    *graph=object; return true;
}
bool ComfyWorkflow::validate(const QJsonObject& graph,QString* error) {
    if(graph.isEmpty())return fail(error,"The API workflow is empty.");
    QHash<QString,QStringList> dependencies;
    for(auto it=graph.begin();it!=graph.end();++it) {
        auto node=it.value().toObject();
        if(!it.value().isObject() || node["class_type"].toString().isEmpty() || !node["inputs"].isObject())
            return fail(error,"Invalid API node: "+it.key());
        auto inputs=node["inputs"].toObject();
        for(auto input=inputs.begin();input!=inputs.end();++input) {
            if(!input.value().isArray())continue;
            auto link=input.value().toArray();
            if(link.size()!=2 || !link[0].isString() || !link[1].isDouble())continue;
            const auto slot=link[1].toDouble();
            if(!graph.contains(link[0].toString()) || slot<0 || std::floor(slot)!=slot)
                return fail(error,"Invalid link at "+it.key()+"."+input.key());
            dependencies[it.key()]<<link[0].toString();
        }
    }
    QSet<QString> visited,active;
    std::function<bool(const QString&)> visit=[&](const QString& id) {
        if(active.contains(id))return false;
        if(visited.contains(id))return true;
        active.insert(id);
        for(const auto& upstream:dependencies.value(id))if(!visit(upstream))return false;
        active.remove(id);visited.insert(id);return true;
    };
    for(auto it=graph.begin();it!=graph.end();++it)if(!visit(it.key()))return fail(error,"Workflow contains a dependency cycle.");
    if(error)error->clear(); return true;
}
bool ComfyWorkflow::bind(QJsonObject* graph,const ComfyBinding& binding,const QJsonValue& value,QString* error) {
    if(!graph || !graph->contains(binding.nodeId))return fail(error,"Binding node not found: "+binding.nodeId);
    auto node=graph->value(binding.nodeId).toObject();auto inputs=node["inputs"].toObject();
    if(!inputs.contains(binding.input))return fail(error,"Binding input not found: "+binding.nodeId+"."+binding.input);
    if(inputs[binding.input].isArray())return fail(error,"Binding must target an explicit literal, not a graph link.");
    inputs[binding.input]=value;node["inputs"]=inputs;(*graph)[binding.nodeId]=node;
    if(error)error->clear();return true;
}
bool ComfyWorkflow::endpoint(const QString& text,QUrl* normalized,QString* error) {
    QUrl url(text.trimmed(),QUrl::StrictMode);
    if(!url.isValid() || (url.scheme()!="http" && url.scheme()!="https") || url.host().isEmpty()
       || !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment())
        return fail(error,"Comfy server requires an HTTP(S) URL without credentials, query or fragment.");
    url.setScheme(url.scheme().toLower());url.setHost(url.host().toLower());
    if((url.scheme()=="http" && url.port()==80) || (url.scheme()=="https" && url.port()==443))url.setPort(-1);
    url=url.adjusted(QUrl::NormalizePathSegments);
    auto path=url.path();if(!path.endsWith('/'))path+='/';url.setPath(path);
    if(normalized)*normalized=url;if(error)error->clear();return true;
}
QStringList ComfyWorkflow::outputNodes(const QJsonObject& graph) {
    QStringList outputs;for(auto it=graph.begin();it!=graph.end();++it){
        const auto type=it.value().toObject()["class_type"].toString();
        if(type=="SaveImage" || type=="SaveImageAdvanced" || type=="PreviewImage")outputs<<it.key();
    }return outputs;
}
bool ComfyWorkflow::prepare(ImageRequest* request,const QJsonObject& graph,QStringList outputs,
                           const QString& serverUrl,bool internalPrompt,const ComfyBinding& promptBinding,QString* error) {
    if(!request)return fail(error,"Missing Comfy request.");
    if(!validate(graph,error))return false;
    QUrl url;if(!endpoint(serverUrl,&url,error))return false;
    outputs.removeDuplicates();if(outputs.isEmpty())outputs=outputNodes(graph);
    if(outputs.isEmpty())return fail(error,"Select at least one image output node.");
    for(const auto& id:outputs)if(!graph.contains(id))return fail(error,"Output node not found: "+id);
    if(!internalPrompt){
        if(promptBinding.nodeId.trimmed().isEmpty() || promptBinding.input.trimmed().isEmpty())
            return fail(error,"External prompt mode requires a target node and input. Select internal prompt explicitly to keep the workflow prompt.");
        auto copy=graph;const auto node=graph[promptBinding.nodeId].toObject();
        if(!node["inputs"].toObject()[promptBinding.input].isString())return fail(error,"Prompt binding must target a text literal.");
        if(!bind(&copy,promptBinding,request->prompt,error))return false;
    }
    request->provider="comfy-local";
    request->providerOptions={{"workflow",graph},{"outputNodes",QJsonArray::fromStringList(outputs)},
        {"serverUrl",url.toString(QUrl::FullyEncoded)},{"useWorkflowPrompt",internalPrompt}};
    if(!internalPrompt)request->providerOptions["promptBinding"]=QJsonObject{{"nodeId",promptBinding.nodeId},{"input",promptBinding.input}};
    if(error)error->clear();return true;
}
QStringList ComfyWorkflow::classes(const QJsonObject& graph) {
    QSet<QString> result;for(auto node:graph)result.insert(node.toObject()["class_type"].toString());
    auto list=result.values();list.sort();return list;
}
bool ComfyWorkflow::prepareNode(ImageRequest* request,const Canvas::NodeEntity& node,QString* error) {
    auto property=[&](const char* key,const char* fallback=""){return QString::fromStdString(node.getProperty(key,fallback));};
    QJsonObject graph;
    if(!parseApi(property("comfy_workflow_json").toUtf8(),&graph,error))return false;
    const auto outputs=property("comfy_output_nodes").split(QRegularExpression("[,;\\s]+"),Qt::SkipEmptyParts);
    if(!prepare(request,graph,outputs,property("comfy_server_url","http://127.0.0.1:8188"),
        property("comfy_use_workflow_prompt","false")=="true",
        {property("comfy_prompt_binding_node"),property("comfy_prompt_binding_input")},error))return false;
    QJsonParseError parse;
    const auto document=QJsonDocument::fromJson(property("comfy_image_bindings","{}").toUtf8(),&parse);
    if(parse.error!=QJsonParseError::NoError || !document.isObject())return fail(error,"Image bindings must be a JSON object.");
    const auto bindings=document.object();
    auto roles=request->imageRoles;
    if(roles.isEmpty() && !request->images.isEmpty())roles["a"]=request->images;
    if(!request->maskPath.isEmpty())roles["mask"]={request->maskPath};
    QSet<QString> targets;
    if(property("comfy_use_workflow_prompt","false")!="true")targets.insert(property("comfy_prompt_binding_node")+"\n"+property("comfy_prompt_binding_input"));
    for(auto it=roles.begin();it!=roles.end();++it) {
        if(it.value().isEmpty())continue;
        const auto raw=bindings[it.key()];
        const QJsonArray list=raw.isArray()?raw.toArray():raw.isObject()?QJsonArray{raw}:QJsonArray{};
        if(list.size()!=it.value().size())return fail(error,"Configure one image binding per original for role "+it.key()+".");
        for(const auto& value:list) {
            const auto b=value.toObject();const ComfyBinding binding{b["nodeId"].toString(),b["input"].toString()};
            const auto key=binding.nodeId+"\n"+binding.input;
            if(targets.contains(key))return fail(error,"Image/prompt bindings collide at "+binding.nodeId+"."+binding.input);
            targets.insert(key);
            auto copy=graph;
            if(!graph[binding.nodeId].toObject()["inputs"].toObject()[binding.input].isString() || !bind(&copy,binding,"preflight",error))
                return fail(error,"Image binding must target a filename literal: "+binding.nodeId+"."+binding.input);
        }
    }
    if(request->outpaint)return fail(error,"Comfy outpaint requires an explicitly prepared workflow and canvas; automatic outpaint is unavailable.");
    request->providerOptions["imageBindings"]=bindings;
    if(error)error->clear();return true;
}
QStringList ComfyWorkflow::serverImageNames(const QJsonObject& graph) {
    QStringList images;
    for(auto node:graph)if(node.toObject()["class_type"].toString()=="LoadImage")
        images<<node.toObject()["inputs"].toObject()["image"].toString();
    images.removeDuplicates();return images;
}
}
