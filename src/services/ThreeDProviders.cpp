#include "ThreeDProvider.h"
#include "TripoProvider.h"

namespace Services::ThreeDProviders {

namespace {
ThreeDProvider &tripo() {
    static TripoProvider provider(TripoClient::instance());
    return provider;
}
} // namespace

QString normalizeId(const QString &id) {
    const auto clean = id.trimmed().toLower();
    return ids().contains(clean) ? clean : QString::fromLatin1(kDefault);
}

ThreeDProvider &get(const QString &id) {
    Q_UNUSED(id);
    return tripo();
}

QStringList ids() { return {QStringLiteral("tripo")}; }

void cancel(const QString &id) {
    if (id.isEmpty()) return;
    for (const auto &provider : ids())
        get(provider).cancelTask(id);
}

} // namespace Services::ThreeDProviders
