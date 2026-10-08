#include "BlendModes.h"

namespace QuickCanvas {

static const std::vector<BlendModeInfo> s_blendModes = {
    { BlendMode::Normal,   "Normal",   "Обычный" },
    { BlendMode::Multiply, "Multiply", "Умножение" },
    { BlendMode::Screen,   "Screen",   "Осветление (Screen)" },
    { BlendMode::Overlay,  "Overlay",  "Перекрытие" },
    { BlendMode::Darken,   "Darken",   "Затемнение" },
    { BlendMode::Lighten,  "Lighten",  "Замена светлым" }
};

const std::vector<BlendModeInfo>& BlendModes::getAllModes() {
    return s_blendModes;
}

QString BlendModes::getModeName(BlendMode mode) {
    for (const auto& info : s_blendModes) {
        if (info.mode == mode) return info.name;
    }
    return "Normal";
}

QString BlendModes::getLocalizedName(BlendMode mode) {
    for (const auto& info : s_blendModes) {
        if (info.mode == mode) return info.localizedName;
    }
    return "Обычный";
}

BlendMode BlendModes::fromString(const QString& name) {
    for (const auto& info : s_blendModes) {
        if (info.name.compare(name, Qt::CaseInsensitive) == 0 ||
            info.localizedName.compare(name, Qt::CaseInsensitive) == 0) {
            return info.mode;
        }
    }
    return BlendMode::Normal;
}

QPainter::CompositionMode BlendModes::toCompositionMode(BlendMode mode) {
    switch (mode) {
        case BlendMode::Normal:   return QPainter::CompositionMode_SourceOver;
        case BlendMode::Multiply: return QPainter::CompositionMode_Multiply;
        case BlendMode::Screen:   return QPainter::CompositionMode_Screen;
        case BlendMode::Overlay:  return QPainter::CompositionMode_Overlay;
        case BlendMode::Darken:   return QPainter::CompositionMode_Darken;
        case BlendMode::Lighten:  return QPainter::CompositionMode_Lighten;
        default:                  return QPainter::CompositionMode_SourceOver;
    }
}

} // namespace QuickCanvas
