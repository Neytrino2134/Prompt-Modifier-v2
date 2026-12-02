#pragma once
#include "services/GlbModelLoader.h"
#include <algorithm>
#include <cmath>

namespace ModelViewer {
inline QSize frameSize(const Services::GlbRenderOptions& options) {
    QSize size(qMax(1, options.width), qMax(1, options.height));
    // Native viewport pixels (callers pass device pixels); the cap only guards huge requests.
    if (qMax(size.width(), size.height()) > 4096)
        size.scale(4096, 4096, Qt::KeepAspectRatio);
    return size.expandedTo(QSize(1, 1));
}

// Zoom is 2.5 / distance, so the closest camera gives 300%.
constexpr float minDistance = 2.5f / 3.f;

// Model units moved per device pixel at the given distance, for screen-locked panning.
inline float panPerPixel(QSize size, float distance) {
    return 2.f * std::clamp(distance, minDistance, 12.f) / (2.2f * float(qMax(1, qMin(size.width(), size.height()))));
}

struct Projection {
    QMatrix4x4 rotation, clip;

    Projection(QSize size, const Services::GlbRenderOptions& options) {
        const float distance = std::isfinite(options.distance) ? std::clamp(options.distance, minDistance, 12.f) : 2.5f;
        // glTF is right-handed (+Y up, +Z front); the D3D view looks down +Z. Flipping Z here keeps
        // the model unmirrored and puts the camera on the +Z (front) side; lighting shares this space.
        rotation.scale(1, 1, -1);
        rotation.rotate(std::isfinite(options.pitch) ? options.pitch : 20.f, 1, 0, 0);
        rotation.rotate(std::isfinite(options.yaw) ? options.yaw : 0.f, 0, 1, 0);
        const float edge = float(qMin(size.width(), size.height()));
        QMatrix4x4 view;
        view.translate(std::isfinite(options.panX) ? options.panX : 0.f,
                       std::isfinite(options.panY) ? options.panY : 0.f, distance);

        constexpr float nearZ = 0.05f, farZ = 20.f;
        QMatrix4x4 projection;
        const float focal = options.perspective ? 2.2f : 2.2f / distance;
        projection(0,0) = focal * edge / size.width();
        projection(1,1) = focal * edge / size.height();
        if (options.perspective) {
            projection(2,2) = farZ / (farZ - nearZ);
            projection(2,3) = -nearZ * farZ / (farZ - nearZ);
            projection(3,2) = 1.f;
            projection(3,3) = 0.f;
        } else {
            projection(2,2) = 1.f / (farZ - nearZ);
            projection(2,3) = -nearZ / (farZ - nearZ);
        }
        clip = projection * view * rotation;
    }
};

QImage renderGpu(const Services::GlbMesh& mesh, const Services::GlbRenderOptions& options);
}
