#pragma once
#include <QColor>
#include <QHash>
#include <QStringList>
#include <vector>
#include <algorithm>

namespace UI::Theme {
// violet: toggles, Sequence mode (#3c3da8); emerald: Batch API (#0d9488). Both are fixed accents in every theme
// and are never remapped by color().
struct Palette {QString id,name;QColor primary,secondary;QColor violet=QColor("#3c3da8"),emerald=QColor("#0d9488");};
inline const std::vector<Palette>& palettes() {
    static const std::vector<Palette> values={
        {"classic","Classic",QColor("#00d2ff"),QColor("#10b981")},
        {"midnight","Midnight Blue",QColor("#60a5fa"),QColor("#a78bfa")},
        {"obsidian","Obsidian Dark",QColor("#a1a1aa"),QColor("#38bdf8")},
        {"matrix","Emerald Matrix",QColor("#34d399"),QColor("#38bdf8")},
        {"violet","Deep Violet",QColor("#a78bfa"),QColor("#f472b6")},
        {"solarized","Solarized Dark",QColor("#b58900"),QColor("#2aa198")},
        {"slate","Slate Minimal",QColor("#94a3b8"),QColor("#c084fc")}};
    return values;
}
inline const Palette& find(const QString& name) {
    for(const auto& p:palettes())if(p.id==name || p.name==name)return p;
    // Retain compatibility with the old default theme name and header menu id.
    return palettes().front();
}
inline QStringList names(){QStringList values;for(const auto& p:palettes())values<<p.name;return values;}
inline Palette current=palettes().front();
inline quint64 revision=1;
inline bool tintBackgrounds=true;
inline QHash<quint64,QColor> colorCache;
inline bool set(const QString& name,bool backgrounds=true) {
    const auto next=find(name);if(current.id==next.id && tintBackgrounds==backgrounds)return false;
    current=next;tintBackgrounds=backgrounds;++revision;colorCache.clear();return true;
}
inline bool standard(){return current.id=="classic";}
inline QColor primary(){return current.primary;}
inline QColor secondary(){return current.secondary;}
inline QColor violet(){return current.violet;}
inline QColor emerald(){return current.emerald;}
inline QColor accent(bool auxiliary=false){return auxiliary?secondary():primary();}
// Compatibility adapter for the existing dark chrome palette. It preserves
// luminance, alpha, neutral text and semantic danger/warning colours. Media and
// user-authored colours never pass through this adapter.
inline QColor color(const QColor& original,bool auxiliary=false,bool control=false) {
    if(standard() || !original.isValid())return original;
    // Without theme backgrounds every dark surface, including controls, keeps the Classic fill.
    if(!tintBackgrounds && original.valueF()<.42f)return original;
    const quint64 key=quint64(original.rgba())|(quint64(auxiliary)<<32)|(quint64(control)<<33);
    if(auto i=colorCache.constFind(key);i!=colorCache.cend())return *i;
    QColor result=original;
    const int hue=original.hsvHue();const float saturation=original.hsvSaturationF(),value=original.valueF();
    if(saturation>.16f && hue>=100 && hue<=300) {
        const bool extra=auxiliary;
        const auto target=accent(extra);
        const float targetHue=target.hsvHueF()<0?0.61f:target.hsvHueF();
        const float targetSaturation=target.hsvSaturationF();
        result=QColor::fromHsvF(targetHue,std::clamp(saturation*targetSaturation,0.f,1.f),value,original.alphaF());
    }
    colorCache.insert(key,result);return result;
}
inline QColor color(int r,int g,int b,int a=255){return color(QColor(r,g,b,a));}
inline QColor color(const char* hex){return color(QColor(QString::fromLatin1(hex)));}
template<class Color> inline Color gpu(const Color& original) {
    if(standard())return original;
    const auto mapped=color(QColor::fromRgbF(original.x,original.y,original.z,original.w));
    return {float(mapped.redF()),float(mapped.greenF()),float(mapped.blueF()),float(mapped.alphaF())};
}
// Window outlines are accents: they follow the theme even when backgrounds stay Classic.
inline QColor border(const QColor& original) {
    if(tintBackgrounds)return color(original);
    tintBackgrounds=true;const auto result=color(original);tintBackgrounds=false;return result;
}
inline QColor button(const QColor& original){return tintBackgrounds?color(original,false,true):original;}
inline QColor icon(const QColor& original,bool=false) {
    if(standard() || !original.isValid() || original==QColor("#53677d"))return original;
    const int hue=original.hsvHue();
    if((hue>=0 && hue<95 && original.hsvSaturationF()>.45f) || original.valueF()<.35f)return original;
    if(original.valueF()>.95f && original.hsvSaturationF()<.12f)return original;
    auto result=primary();result.setAlpha(original.alpha());return result;
}
}