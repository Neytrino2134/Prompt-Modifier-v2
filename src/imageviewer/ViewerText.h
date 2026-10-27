#pragma once
#include "app/Localization.h"
#include <QString>

namespace ImageViewerApp {
// The viewer follows PromptModifier's interface language (interface/language).
inline QString L(const char* english,const char* russian) {
    return QString::fromUtf8(UI::I18n::Controller::instance().language()=="RU"?russian:english);
}
}
