#include "ImageEditorPlan.h"
#include "canvas/ImageInputSources.h"
#include "ComfyWorkflow.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

namespace Services {
void ImageEditorPlan::addPromptInput(EditorInputs& inputs,const QString& text) {
    const auto doc=QJsonDocument::fromJson(text.toUtf8()); bool recognized=false;
    auto read=[&](const QJsonArray& array) {
        int position=0;
        for(const auto& value:array) {
            const auto o=value.toObject();const int index=o["frameNumber"].toInt(position+1)-1;++position;
            if(index>=0 && index<1024 && o["prompt"].isString()) {inputs.framePrompts[index]=o["prompt"].toString();recognized=true;}
        }
    };
    if(doc.isArray()) read(doc.array());
    if(doc.isObject()) {
        auto o=doc.object();read(o["sourcePrompts"].toArray());read(o["modifiedPrompts"].toArray());
        if(o["type"].toString()=="script-prompt-modifier-data") read(o.contains("finalPrompts")?o["finalPrompts"].toArray():o["prompts"].toArray());
    }
    if(!recognized && !text.trimmed().isEmpty()) inputs.text<<text;
}
EditorPlan ImageEditorPlan::build(const Canvas::NodeEntity& node,EditorInputs inputs,const QString& document) {
    EditorPlan plan;
    if(!inputs.imagesA.isEmpty()&&node.getProperty(Canvas::ImageInputSources::key(node,false),"missing")!="missing"){
        QStringList manual;for(const auto& p:Canvas::ImageInputSources::manual(node,false))manual<<QString::fromStdString(p);inputs.imagesA=inputs.imagesA+manual;
    }
    if(!inputs.imagesB.isEmpty()&&node.getProperty(Canvas::ImageInputSources::key(node,true),"missing")!="missing"){
        QStringList manual;for(const auto& p:Canvas::ImageInputSources::manual(node,true))manual<<QString::fromStdString(p);inputs.imagesB=inputs.imagesB+manual;
    }
    if(inputs.imagesA.isEmpty())for(const auto& p:node.getEditorInputImages()) inputs.imagesA<<QString::fromStdString(p);
    if(inputs.imagesA.isEmpty() && !node.getImagePathA().empty()) inputs.imagesA<<QString::fromStdString(node.getImagePathA());
    if(inputs.imagesB.isEmpty())for(const auto& p:node.getEditorInputImagesB()) inputs.imagesB<<QString::fromStdString(p);
    if(inputs.imagesB.isEmpty() && !node.getImagePathB().empty()) inputs.imagesB<<QString::fromStdString(node.getImagePathB());
    { // only the checked Input B images are sent as shared references
        QStringList checkedB;
        for(int i=0;i<std::min(64,int(inputs.imagesB.size()));++i)if(node.isEditorInputChecked(i,true))checkedB<<inputs.imagesB[i];
        inputs.imagesB=checkedB;
    }
    std::vector<int> sourceIndices;
    if(node.isSequenceMode()) {
        QStringList selectedImages;
        for(int i=0;i<std::min(64,int(inputs.imagesA.size()));++i)if(node.isEditorInputChecked(i)&&!inputs.imagesA[i].isEmpty()){selectedImages<<inputs.imagesA[i];sourceIndices.push_back(i);}
        inputs.imagesA=selectedImages;
    }
    auto selected=[&](int index){return node.isSequenceMode() || node.isEditorInputChecked(index);};
    QMap<int,QString> localPrompts;
    const auto local=QJsonDocument::fromJson(QString::fromStdString(node.getProperty("editor_frame_prompts","{}")).toUtf8()).object();
    for(auto it=local.begin();it!=local.end();++it) {bool ok=false;int index=it.key().toInt(&ok);if(ok && index>=0)localPrompts[index]=it.value().toString();}
    const int count=node.isSequenceMode()?std::min(64,int(inputs.imagesA.size())):1;
    for(int index=0;index<count;++index) {
        const int sourceIndex=node.isSequenceMode()?sourceIndices[index]:index;
        if(node.isSequenceMode() && (!node.isEditorOutputChecked(index) || index<node.getEditorRangeStart()-1 || index>=node.getEditorRangeEnd())) continue;
        if(node.isSequenceMode() && !node.isSequentialEditingWithPrompts() && !inputs.imagesA.isEmpty()) {
            const int inputIndex=index<inputs.imagesA.size()?index:(inputs.imagesA.size()==1?0:-1);
            if(inputIndex<0 || !selected(inputIndex) || inputs.imagesA[inputIndex].isEmpty())continue;
        }
        ImageRequest r;r.nodeTitle=QString::fromStdString(node.getTitle())+QString(" / Frame %1").arg(index+1);
        r.owner=document+":"+QString::number(node.getId());r.frame=index;
        r.model=QString::fromStdString(node.getModel());r.provider=QString::fromStdString(node.getProperty("provider","gemini"));r.aspectRatio=QString::fromStdString(node.getAspectRatio());r.resolution=QString::fromStdString(node.getResolution());
        r.fitImages=node.getProperty("enable_aspect_ratio","0")=="1";r.crop169=node.getProperty("auto_crop_169","0")=="1";
        r.quality=QString::fromStdString(node.getQuality());r.outputFormat=QString::fromStdString(node.getOutputFormat());
        r.providerOptions["complexity"]=QString::fromStdString(node.getProperty("openai_complexity","high"));
        r.providerOptions["svgModel"]=QString::fromStdString(node.getProperty("openai_svg_model","gpt-6.1-sol"));
        if(r.model=="gemini-nano-banana-2.1") { // Gemini-only options chosen in the node's settings row
            const auto level=QString::fromStdString(node.getProperty("gemini_thinking",""));
            if(QStringList{"minimal","medium","high"}.contains(level))r.providerOptions["thinkingLevel"]=level;
            if(node.getProperty("gemini_search","0")=="1")r.providerOptions["webSearch"]="1";
        }
        r.autoSave=node.isAutoDownload();r.maskPath=QString::fromStdString(node.getProperty("editor_mask_path",""));
        r.outpaint=node.getProperty("enable_outpainting",node.getProperty("outpaint","false"))=="1" || node.getProperty("outpaint","false")=="true";
        r.outpaintPrompt=QString::fromStdString(node.getProperty("outpainting_prompt","{main_prompt}. Fill the white areas to naturally expand the original scene."));
        QString base=QString::fromStdString(node.getContentText());
        if(node.isSequenceMode() && (node.isSequentialPromptMode() || node.isSequentialEditingWithPrompts())) {
            if(inputs.framePrompts.contains(sourceIndex)) base=inputs.framePrompts[sourceIndex];
            else if(localPrompts.contains(sourceIndex)) base=localPrompts[sourceIndex];
        }
        QStringList prompts=inputs.text;if(!base.trimmed().isEmpty())prompts.prepend(base);r.prompt=prompts.join(", ");
        if(r.prompt.trimmed().isEmpty() && !(r.provider=="comfy-local" && node.getProperty("comfy_use_workflow_prompt","false")=="true")) {plan.frames.clear();plan.error="Enter or connect a prompt for the selected frames.";return plan;}
        if(!node.isSequenceMode()) {
            for(int i=0;i<inputs.imagesA.size();++i) if(selected(i) && !inputs.imagesA[i].isEmpty()) r.images<<inputs.imagesA[i];
            r.images<<inputs.imagesB;
        } else if(node.isSequentialEditingWithPrompts()) r.images=inputs.imagesB;
        else {
            if(index<inputs.imagesA.size()) {
                if(!selected(index))continue;
                if(inputs.imagesA[index].isEmpty())continue;
                r.images<<inputs.imagesA[index];
            } else if(inputs.imagesA.size()==1 && selected(0)) r.images<<inputs.imagesA.first();
            else if(!inputs.imagesA.isEmpty())continue;
            if(node.isSequentialCombinationMode())r.images<<inputs.imagesB;
        }
        if(!r.maskPath.isEmpty() && !node.getProperty("editor_mask_source","").empty()) {
            const auto source=QString::fromStdString(node.getProperty("editor_mask_source",""));
            const int maskFrame=QString::fromStdString(node.getProperty("editor_mask_frame","0")).toInt();
            if((node.isSequenceMode() && sourceIndex!=maskFrame) || r.images.isEmpty() || r.images.first()!=source)r.maskPath.clear();
        }
        const int referenceLimit=r.provider=="openai"?16:14;
        if(r.images.size()>referenceLimit) {plan.frames.clear();plan.error=QString("At most %1 reference images may be used for one frame.").arg(referenceLimit);return plan;}
        if(r.provider=="comfy-local") {
            // Retain A/B identities: a flattened list cannot bind two workflow image loaders.
            if(!node.isSequenceMode()) {
                for(int i=0;i<inputs.imagesA.size();++i)if(selected(i) && !inputs.imagesA[i].isEmpty())r.imageRoles["a"]<<inputs.imagesA[i];
                if(!inputs.imagesB.isEmpty())r.imageRoles["b"]=inputs.imagesB;
            } else if(node.isSequentialEditingWithPrompts()) {
                if(!inputs.imagesB.isEmpty())r.imageRoles["b"]=inputs.imagesB;
            } else {
                if(!inputs.imagesA.isEmpty())r.imageRoles["a"]={inputs.imagesA.value(index<inputs.imagesA.size()?index:0)};
                if(node.isSequentialCombinationMode() && !inputs.imagesB.isEmpty())r.imageRoles["b"]=inputs.imagesB;
            }
            if(node.isBatchApiMode()) {plan.frames.clear();plan.error="Gemini Batch API cannot execute Comfy workflows. Disable Batch API and use the generation queue.";return plan;}
            if(!ComfyWorkflow::prepareNode(&r,node,&plan.error)) {plan.frames.clear();return plan;}
        }
        plan.frames.push_back({index,r});
    }
    if(plan.frames.isEmpty())plan.error="No frames selected for generation.";
    return plan;
}
}
