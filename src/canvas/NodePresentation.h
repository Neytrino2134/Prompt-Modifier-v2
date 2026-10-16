#pragma once
#include <QSettings>
#include <algorithm>
#include <cmath>

namespace Canvas::NodePresentation {
inline float zoom=1.f;
inline float fieldPointSize=9.5f;
inline bool adaptiveFields=false;
inline unsigned revision=1;
inline bool simple(){return zoom<.66f;}
inline float compensation(){return 1.f/std::clamp(zoom,.05f,1.f);}
inline float fieldScale(){return fieldPointSize/9.5f*(adaptiveFields?compensation():1.f);}
inline void load() {
    QSettings settings("PromptModifier2","PromptModifierApp");
    fieldPointSize=std::clamp(settings.value("interface/node_field_font_size",9.5).toFloat(),7.f,32.f);
    adaptiveFields=settings.value("interface/adaptive_node_field_font",false).toBool();
    ++revision;
}
}
