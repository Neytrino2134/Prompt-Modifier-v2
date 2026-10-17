#pragma once
#include <QSettings>
#include <algorithm>
#include <cmath>

namespace Canvas::NodePresentation {
inline float zoom=1.f;
inline float fieldPointSize=9.5f;
inline bool adaptiveFields=false;
inline bool adaptiveTitles=true;
inline bool evenlySpacedPorts=true;
inline unsigned revision=1;
inline bool simple(){return zoom<.30f;}
inline float compensation(){return 1.f/std::clamp(zoom,.05f,1.f);}
// Share discrete layout steps between painting, hit testing and the texture cache.
// Tiny wheel/trackpad changes only transform cached cards on the GPU.
inline float adaptiveScale(){return std::round(compensation()*16.f)/16.f;}
inline float titleScale(){return adaptiveTitles?adaptiveScale():1.f;}
inline float fieldScale(){return fieldPointSize/9.5f*(adaptiveFields?adaptiveScale():1.f);}
inline void load() {
    QSettings settings("PromptModifier2","PromptModifierApp");
    fieldPointSize=std::clamp(settings.value("interface/node_field_font_size",9.5).toFloat(),7.f,32.f);
    adaptiveFields=settings.value("interface/adaptive_node_field_font",false).toBool();
    adaptiveTitles=settings.value("interface/adaptive_node_title_font",true).toBool();
    evenlySpacedPorts=settings.value("interface/evenly_spaced_ports",true).toBool();
    ++revision;
}
}
