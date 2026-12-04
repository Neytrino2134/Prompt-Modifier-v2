#pragma once

#include "ThreeDProvider.h"
#include "TripoModels.h"
#include "TokenHub3DModels.h"
#include <cstdlib>
#include <string>

namespace Services::ThreeDNode {

// Node properties of the 3D Generation node, shared by the canvas actions, the painter and the graph.
// Tripo keeps its original keys; Hy3D settings live under threed_hy_* so switching providers keeps both.
template <class Node> QString property(const Node &node, const char *key, const char *fallback) {
    return QString::fromStdString(node.getProperty(key, fallback));
}

template <class Node> QString providerId(const Node &node) {
    return ThreeDProviders::normalizeId(property(node, "threed_provider", ThreeDProviders::kDefault));
}

template <class Node> bool isHy3d(const Node &node) { return providerId(node) == QLatin1String("hy3d"); }

template <class Node> ThreeDProvider &provider(const Node &node) { return ThreeDProviders::get(providerId(node)); }

// Model id as the node's provider understands it.
template <class Node> QString model(const Node &node) {
    if (isHy3d(node)) return TokenHub3D::normalizeModel(property(node, "threed_hy_model", TokenHub3D::kDefaultModel));
    return Tripo::normalizeModel(property(node, "threed_model_version", Tripo::kDefaultModel));
}

// Settings and mode; image paths and the prompt are filled in by the caller.
template <class Node> ThreeDRequest settings(const Node &node) {
    ThreeDRequest request;
    request.mode = property(node, "threed_mode", "multiview_to_3d");
    request.model = model(node);
    if (isHy3d(node)) {
        request.texture = property(node, "threed_hy_texture", "true") == "true";
        request.pbr = property(node, "threed_hy_pbr", "false") == "true";
        request.faceLimit = property(node, "threed_hy_faces", "0").toInt();
        request.options = {{"face_strict", property(node, "threed_hy_face_strict", "false") == "true"},
                           {"style", request.mode == "text_to_3d" ? property(node, "threed_hy_style", "") : QString()},
                           {"seamless", property(node, "threed_hy_seamless", "false") == "true"},
                           {"tex_res", property(node, "threed_hy_tex_res", TokenHub3D::kDefaultTextureResolution)},
                           {"bake_lighting", property(node, "threed_hy_bake", "false") == "true"}};
        return request;
    }
    request.texture = property(node, "threed_texture", "true") == "true";
    request.pbr = property(node, "threed_pbr", "true") == "true";
    request.faceLimit = property(node, "threed_face_limit", "0").toInt();
    request.options = {{"texture_quality", property(node, "threed_texture_quality", "standard")},
                       {"texture_alignment", property(node, "threed_texture_alignment", "original_image")},
                       {"quad", property(node, "threed_quad_mesh", "false") == "true"},
                       {"model_seed", property(node, "threed_model_seed", "-1").toInt()},
                       {"texture_seed", property(node, "threed_texture_seed", "-1").toInt()}};
    return request;
}

// "≈70 cr / $1.40" for one task with the node's settings; empty when the provider has no price.
template <class Node> QString priceEstimate(const Node &node) {
    auto &p = provider(node);
    const auto caps = p.capabilities(model(node));
    const bool texture = property(node, isHy3d(node) ? "threed_hy_texture" : "threed_texture", "true") == "true";
    const int credits = texture ? caps.creditsTextured : caps.creditsGeometry;
    if (credits <= 0 || caps.usdPerCredit <= 0) return {};
    return QString("≈%1 cr / $%2").arg(credits).arg(credits * caps.usdPerCredit, 0, 'f', 2);
}

} // namespace Services::ThreeDNode
