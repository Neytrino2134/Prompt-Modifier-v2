#pragma once

#include <QString>
#include <QStringList>
#include <vector>

namespace Services::Tripo {

// Geometry models accepted by POST /v3/generation/{image,multiview}-to-model (field "model").
// Source: developers.tripo3d.com/en/docs/models-and-versions, checked 2026-12-04.
struct ModelOption {
    const char *id;
    const char *label;
    const char *badge;
    int maxFaces;     // triangle face_limit ceiling in standard geometry mode
    int maxQuadFaces; // 0: quad output is not supported
};

inline constexpr const char *kDefaultModel = "v3.1-20260211";

inline const std::vector<ModelOption> &models() {
    static const std::vector<ModelOption> list{
        // H3.5 is not in the official model table yet. The id comes from the ComfyUI Tripo H3.5
        // guide and the SandBase "H3.5 Preview" page; keep it marked as a preview until Tripo lists it.
        {"v3.5-20261108", "H3.5 (preview)", "Preview", 2000000, 150000},
        {"v3.1-20260211", "H3.1", "Recommended", 1500000, 150000},
        {"v3.0-20250812", "H3.0", "Stable", 1000000, 150000},
        {"P2-20260801", "P2", "Low poly", 50000, 25000},
        {"P1-20260311", "P1", "Precision", 20000, 0},
    };
    return list;
}

inline const ModelOption *findModel(const QString &id) {
    for (const auto &option : models())
        if (id == QLatin1String(option.id))
            return &option;
    return nullptr;
}

// Old saves keep ids Tripo has retired (v2.5 and older answer HTTP 400, code 2015) or the
// Turbo/"default" ids Tripo no longer lists. They run on the current default instead.
inline QString normalizeModel(const QString &id) {
    return findModel(id.trimmed()) ? id.trimmed() : QString::fromLatin1(kDefaultModel);
}

inline QString modelLabel(const QString &id) {
    const auto *option = findModel(id);
    return option ? QString::fromLatin1(option->label) : id;
}

} // namespace Services::Tripo
