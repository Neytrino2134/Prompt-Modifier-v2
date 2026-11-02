#pragma once
#include <QSettings>
#include <QColor>
namespace UI::GlassAppearance {
inline bool borderEnabled=true;
inline bool shimmerEnabled=true;
// "Flat" panel style: opaque panels drawn with one solid colour instead of the vertical gradient.
inline bool flatPanels=false;
inline QColor flatPanelColor() {return QColor(22,33,49);}
inline QColor borderColor=QColor("#c7deff");
inline QColor color(const QString& name) {
    if(name=="gray")return QColor("#7c8da3");
    if(name=="navy")return QColor("#233b57");
    if(name=="black")return QColor("#080f1b");
    return QColor("#c7deff");
}
inline void load() {QSettings s("PromptModifier2","PromptModifierApp");flatPanels=s.value("interface/panel_style","glass").toString()=="solid";shimmerEnabled=s.value("interface/glass_shimmer_enabled",true).toBool();borderEnabled=s.value("interface/glass_border_enabled",true).toBool();borderColor=color(s.value("interface/glass_border_color","white").toString());}
}
