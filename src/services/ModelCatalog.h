#pragma once
#include <QString>
#include <QStringList>
#include <QSettings>
#include <vector>
#include <algorithm>
#include <cmath>
namespace Services::Models {
// Public API identifiers verified against the provider catalogs on 2026-10-10.
struct ImageModel {QString id,label,provider,description,badge;};
inline const std::vector<ImageModel>& images() {
    static const std::vector<ImageModel> models={
        {"gemini-nano-banana-2.1","Nano Banana 2.1","gemini","Улучшенные детали, текст и последовательное редактирование. 1K / 2K / 4K.","NEW • FLASH"},
        {"gemini-3-pro-image","Nano Banana Pro","gemini","Сложные композиции, точный текст и профессиональное редактирование. До 4K.","PRO"},
        {"gemini-3.1-flash-image","Nano Banana 2","gemini","Быстрая генерация и редактирование с несколькими изображениями. 512px–4K.","FLASH"},
        {"gemini-3.1-flash-lite-image","Nano Banana 2 Lite","gemini","Минимальная задержка для быстрых вариантов и больших очередей. Только 1K.","LITE"},
        {"gpt-image-2.6-flare","GPT-Image-2.6 Flare","openai","Быстрая генерация и редактирование изображений.","NEW • FAST"},
        {"gpt-image-2.6-sunburst","GPT-Image-2.6 Sunburst","openai","Детальная генерация и редактирование изображений.","NEW • QUALITY"},
        {"gpt-image-2.5-flare","GPT-Image-2.5 Flare","openai","Быстрая повседневная генерация и редактирование изображений.","FAST"},
        {"gpt-image-2.5-sunburst","GPT-Image-2.5 Sunburst","openai","Максимальная точность для сложных визуальных задач и редактирования.","QUALITY"},
        {"gpt-image-2","GPT-Image-2","openai","Генерация и редактирование с настраиваемыми размерами изображения.","IMAGE"}};
    return models;
}
// Settings can switch image models off; switched-off models are left out of the node model menus.
inline bool enabled(const QString& id) {return QSettings("PromptModifier2","PromptModifierApp").value("models/enabled/"+id,true).toBool();}
inline void setEnabled(const QString& id,bool on) {QSettings("PromptModifier2","PromptModifierApp").setValue("models/enabled/"+id,on);}
inline std::vector<ImageModel> enabledImages() {
    std::vector<ImageModel> result;for(const auto& model:images())if(enabled(model.id))result.push_back(model);
    return result.empty()?images():result; // never leave the menu empty
}
inline QString normalize(QString id) {
    if(id=="gemini-3-pro-image-preview")return "gemini-3-pro-image";
    if(id=="gemini-3.1-flash-image-preview")return "gemini-3.1-flash-lite-image";
    if(id.startsWith("imagen-") || id=="gemini-2.0-flash-exp" || id.isEmpty())return "gemini-nano-banana-2.1";
    return id;
}
inline QString label(QString id) {id=normalize(id);for(const auto& model:images())if(model.id==id)return model.label;return id;}
inline QString provider(QString id) {return id.startsWith("gpt-")?"openai":"gemini";}
inline QStringList resolutions(QString id) {
    id=normalize(id);
    if(provider(id)=="openai")return {"Auto","1K","2K","4K"};
    if(id=="gemini-3.1-flash-lite-image" || id=="gemini-2.5-flash-image")return {"1K"};
    if(id=="gemini-3.1-flash-image")return {"512px","1K","2K","4K"};
    return {"1K","2K","4K"};
}
inline QStringList ratios(QString id) {
    if(provider(id)=="openai")return {"Auto","1:1","3:2","2:3","4:3","3:4","16:9","9:16","3:1","1:3"};
    QStringList result={"Auto","1:1","2:3","3:2","3:4","4:3","4:5","5:4","9:16","16:9","21:9"};
    id=normalize(id);if(id=="gemini-nano-banana-2.1" || id=="gemini-3.1-flash-image")result<<"1:4"<<"4:1"<<"1:8"<<"8:1";
    return result;
}
inline QStringList qualities(QString id) {
    if(id.startsWith("gpt-image-2.5") || id.startsWith("gpt-image-2.6"))return {"auto","low","medium","high","xhigh","max"};
    if(provider(id)=="openai")return {"auto","low","medium","high"};
    return {};
}
// GPT Image 2/2.5: multiples of 16, <=3840 per edge, <=8,294,400 pixels.
inline QString outputSize(const QString& ratio,const QString& resolution) {
    if(ratio.compare("auto",Qt::CaseInsensitive)==0 || resolution.compare("auto",Qt::CaseInsensitive)==0)return "auto";
    const auto parts=ratio.split(':');
    const double aspect=parts.size()==2 && parts[1].toDouble()>0?parts[0].toDouble()/parts[1].toDouble():1.;
    const double pixels=resolution=="4K"?8294400.:resolution=="2K"?4194304.:1048576.;
    double w=std::sqrt(pixels*aspect),h=std::sqrt(pixels/aspect);
    const double scale=std::min(1.,3840./std::max(w,h));
    int width=int(w*scale/16)*16,height=int(h*scale/16)*16;
    if(width>3*height)width=3*height;
    if(height>3*width)height=3*width;
    return QString("%1x%2").arg(width).arg(height);
}
inline QStringList flash() {return {"gemini-3.8-flash","gemini-3.6-flash","gemini-3.5-flash-lite","gemini-3.1-flash-lite","gpt-6-luna","gpt-6.1-terra","gpt-6.1-sol"};}
inline QStringList pro() {return {"gemini-3.1-pro-preview","gpt-6-astra","gpt-6.1-sol","gpt-6.1-terra"};}
inline QStringList speech() {return {"gemini-3.8-flash","gemini-3.6-flash","gemini-3.5-transcribe","gpt-transcribe","gpt-4o-transcribe","gpt-4o-mini-transcribe","whisper-1"};}
inline QString speechLabel(QString id) {
    if(id=="gpt-transcribe")return "GPT-Transcribe • OpenAI";
    if(id=="gpt-4o-transcribe")return "GPT-4o Transcribe • OpenAI";
    if(id=="gpt-4o-mini-transcribe")return "GPT-4o mini Transcribe • OpenAI";
    if(id=="whisper-1")return "Whisper • OpenAI";
    if(id=="gemini-3.5-transcribe")return "Gemini 3.5 Transcribe • Speech to Text";
    if(id=="gemini-3.6-flash")return "Gemini 3.6 Flash • Multimodal Audio";
    return "Gemini 3.8 Flash • Multimodal Audio";
}
inline QString speechDefault() {const auto value=QSettings("PromptModifier2","PromptModifierApp").value("models/default_speech","gemini-3.8-flash").toString();return speech().contains(value)?value:QString("gemini-3.8-flash");}
// The text model chosen in the app settings for Flash (fast) or Pro (advanced), from either provider. Unlike
// textDefault(), OpenAI identifiers are kept: only nodes with an OpenAI transport (AI Chat) may use this.
inline QString textSelected(bool advanced=false) {
    QSettings settings("PromptModifier2","PromptModifierApp");
    const auto selected=settings.value(advanced?"models/default_pro":"models/default_text",advanced?"gemini-3.1-pro-preview":"gemini-3.8-flash").toString();
    return (advanced?pro():flash()).contains(selected)?selected:(advanced?QString("gemini-3.1-pro-preview"):QString("gemini-3.8-flash"));
}
inline bool isOpenAiText(const QString& id) {return id.startsWith("gpt-");}
inline QString textDefault(bool advanced=false) {
    QSettings settings("PromptModifier2","PromptModifierApp");
    const auto selected=settings.value(advanced?"models/default_pro":"models/default_text",advanced?"gemini-3.1-pro-preview":"gemini-3.8-flash").toString();
    // The existing Gemini transport must never send an OpenAI identifier to Google.
    return selected.startsWith("gemini-") && !selected.startsWith("gemini-2.0")?selected:(advanced?"gemini-3.1-pro-preview":"gemini-3.8-flash");
}
}
