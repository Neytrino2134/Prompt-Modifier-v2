#pragma once

#include <QString>
#include <vector>

namespace Services::TokenHub3D {

// Tencent Hy3D models on LLM Service TokenHub (POST /v1/api/3d/submit, field "model").
// Source: tencentcloud.com/document/product/1300/86390 (Hy3D 3.6 API Guide), checked 2026-12-04.
// hy-3d-3.1 and hy-3d-express are not added yet: their pages have not been read.
struct ModelOption {
    const char *id;
    const char *label;
    const char *badge;
    int minFaces;
    int maxFaces;
    int defaultFaces;
    int creditsGeometry; // one image, white model
    int creditsTextured; // one image, Normal (geometry + texture)
};

inline constexpr const char *kDefaultModel = "hy-3d-3.6";
inline constexpr double kUsdPerCredit = 0.02;

inline const std::vector<ModelOption> &models() {
    static const std::vector<ModelOption> list{
        {"hy-3d-3.6", "Hy3D 3.6", "Recommended", 1000, 2000000, 2000000, 30, 70},
    };
    return list;
}

inline const ModelOption *findModel(const QString &id) {
    for (const auto &option : models())
        if (id == QLatin1String(option.id))
            return &option;
    return nullptr;
}

inline QString normalizeModel(const QString &id) {
    return findModel(id.trimmed()) ? id.trimmed() : QString::fromLatin1(kDefaultModel);
}

inline QString modelLabel(const QString &id) {
    const auto *option = findModel(id);
    return option ? QString::fromLatin1(option->label) : id;
}

// The region is chosen by host. Each region has a backup host on .tech for network failures.
struct Region {
    const char *id;
    const char *label;
    const char *primaryHost;
    const char *backupHost;
};

inline constexpr const char *kDefaultRegion = "sg";

inline const std::vector<Region> &regions() {
    static const std::vector<Region> list{
        {"sg", "Singapore (global)", "https://tokenhub-intl.tencentcloudmaas.com", "https://tokenhub-intl.tencentcloudmaas.tech"},
        {"gz", "Guangzhou (China)", "https://tokenhub.tencentcloudmaas.com", "https://tokenhub.tencentcloudmaas.tech"},
        {"us", "Silicon Valley (US)", "https://tokenhub-us.tencentcloudmaas.com", "https://tokenhub-us.tencentcloudmaas.tech"},
    };
    return list;
}

inline const Region &findRegion(const QString &id) {
    for (const auto &region : regions())
        if (id == QLatin1String(region.id))
            return region;
    return regions().front();
}

// "style" works with text input only.
struct StyleOption {
    const char *id;
    const char *label;
};

inline const std::vector<StyleOption> &styles() {
    static const std::vector<StyleOption> list{
        {"", "None"},
        {"qinghuaci", "Blue-and-white porcelain"},
        {"china_style", "Chinese style"},
        {"sculpture", "Sculpture"},
        {"cartoon", "Cartoon"},
        {"cyberpunk", "Cyberpunk"},
    };
    return list;
}

inline const char *const kTextureResolutions[] = {"2k", "4k", "8k"};
inline constexpr const char *kDefaultTextureResolution = "4k";

} // namespace Services::TokenHub3D
