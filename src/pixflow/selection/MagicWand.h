#pragma once

#include <QImage>
#include <QPoint>
#include <QColor>

namespace QuickCanvas {

struct MagicWandOptions {
    int tolerance{32};          // 0..255
    bool contiguous{true};      // flood fill vs global color match
    bool antialiasing{true};    // smooth edges
    bool sampleAllLayers{false};
};

class MagicWand {
public:
    static QImage createSelection(const QImage& sourceImage, const QPoint& seedPoint, const MagicWandOptions& options);
    
    // Perceptual color distance in CIELab space (0.0 .. 100.0)
    static double colorDistance(QRgb c1, QRgb c2);

private:
    static void rgbToLab(QRgb rgb, double& L, double& a, double& b);
};

} // namespace QuickCanvas
