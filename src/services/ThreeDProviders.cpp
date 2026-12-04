#include "ThreeDProvider.h"
#include "TripoProvider.h"
#include "TokenHub3DProvider.h"

namespace Services::ThreeDProviders {

namespace {
ThreeDProvider &tripo() {
    static TripoProvider provider(TripoClient::instance());
    return provider;
}
ThreeDProvider &hy3d() {
    static TokenHub3DProvider provider(TokenHub3DClient::instance());
    return provider;
}
} // namespace

QString normalizeId(const QString &id) {
    const auto clean = id.trimmed().toLower();
    return ids().contains(clean) ? clean : QString::fromLatin1(kDefault);
}

ThreeDProvider &get(const QString &id) {
    return normalizeId(id) == QLatin1String("hy3d") ? hy3d() : tripo();
}

QStringList ids() { return {QStringLiteral("tripo"), QStringLiteral("hy3d")}; }

void cancel(const QString &id) {
    if (id.isEmpty()) return;
    for (const auto &provider : ids())
        get(provider).cancelTask(id);
}

} // namespace Services::ThreeDProviders
