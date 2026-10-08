#pragma once

#include <QString>
#include <QPainter>
#include <vector>

namespace QuickCanvas {

enum class BlendMode {
    Normal,
    Multiply,
    Screen,
    Overlay,
    Darken,
    Lighten
};

struct BlendModeInfo {
    BlendMode mode;
    QString name;
    QString localizedName;
};

class BlendModes {
public:
    static const std::vector<BlendModeInfo>& getAllModes();
    static QString getModeName(BlendMode mode);
    static QString getLocalizedName(BlendMode mode);
    static BlendMode fromString(const QString& name);
    static QPainter::CompositionMode toCompositionMode(BlendMode mode);
};

} // namespace QuickCanvas
