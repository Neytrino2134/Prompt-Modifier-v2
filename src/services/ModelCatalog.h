#pragma once
#include <QString>
#include <QStringList>
#include <QSettings>
#include <vector>
namespace Services::Models {
// Public API identifiers verified against the provider catalogs on 2026-10-10.
struct ImageModel {QString id,label,provider,description,badge;};
inline const std::vector<ImageModel>& images() {
    static const std::vector<ImageModel> models={
        {"gemini-nano-banana-2.1","Nano Banana 2.1","gemini","Улучшенные детали, текст и последовательное редактирование. 1K / 2K / 4K.","NEW • FLASH"},
        {"gemini-3-pro-image","Nano Banana Pro","gemini","Сложные композиции, точный текст и профессиональное редактирование. До 4K.","PRO"},
        {"gemini-3.1-flash-image","Nano Banana 2","gemini","Быстрая генерация и редактирование с несколькими изображениями. 512px–4K.","FLASH"},
        {"gemini-3.1-flash-lite-image","Nano Banana 2 Lite","gemini","Минимальная задержка для быстрых вариантов и больших очередей. Только 1K.","LITE"},
        {"gpt-image-2.5-flare","GPT-Image-2.5 Flare","openai","Быстрая повседневная генерация и редактирование изображений.","FAST"},
        {"gpt-image-2.5-sunburst","GPT-Image-2.5 Sunburst","openai","Максимальная точность для сложных визуальных задач и редактирования.","QUALITY"},
        {"gpt-image-2","GPT-Image-2","openai","Генерация и редактирование с настраиваемыми размерами изображения.","IMAGE"}};
    return models;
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
inline QStringList flash() {return {"gemini-3.8-flash","gemini-3.6-flash","gemini-3.5-flash-lite","gemini-3.1-flash-lite","gpt-6-luna","gpt-6.1-sol"};}
inline QStringList pro() {return {"gemini-3.1-pro-preview","gpt-6-astra","gpt-6.1-sol"};}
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
inline QString textDefault(bool advanced=false) {
    QSettings settings("PromptModifier2","PromptModifierApp");
    const auto selected=settings.value(advanced?"models/default_pro":"models/default_text",advanced?"gemini-3.1-pro-preview":"gemini-3.8-flash").toString();
    // The existing Gemini transport must never send an OpenAI identifier to Google.
    return selected.startsWith("gemini-") && !selected.startsWith("gemini-2.0")?selected:(advanced?"gemini-3.1-pro-preview":"gemini-3.8-flash");
}
}
