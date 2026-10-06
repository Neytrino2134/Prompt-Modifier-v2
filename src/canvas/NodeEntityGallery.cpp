#include "NodeEntity.h"
#include <algorithm>
#include <cmath>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QVariant>

namespace Canvas {

std::vector<std::string> NodeEntity::getGallerySources() const {
    std::vector<std::string> sources;
    std::string jsonStr = getProperty("gallery_sources", "");
    if (!jsonStr.empty()) {
        auto doc = QJsonDocument::fromJson(QByteArray::fromStdString(jsonStr));
        if (doc.isArray()) {
            for (const auto &v : doc.array()) {
                sources.push_back(v.toString().toStdString());
            }
        }
    }
    if (sources.empty() && !m_imagePathA.empty()) {
        sources.push_back(m_imagePathA);
    }
    return sources;
}

void NodeEntity::setGallerySources(const std::vector<std::string> &srcs) {
    QJsonArray arr;
    for (const auto &s : srcs) {
        arr.append(QString::fromStdString(s));
    }
    setProperty("gallery_sources", QJsonDocument(arr).toJson(QJsonDocument::Compact).toStdString());
    if (!srcs.empty()) {
        int idx = std::clamp(getGalleryIndex(), 0, static_cast<int>(srcs.size()) - 1);
        setGalleryIndex(idx);
        setImagePathA(srcs[idx]);
    } else {
        setGalleryIndex(0);
        setImagePathA("");
    }
    markDirty();
}

void NodeEntity::addGallerySource(const std::string &src) {
    auto sources = getGallerySources();
    sources.push_back(src);
    setGallerySources(sources);
}

void NodeEntity::cycleGallery(int step) {
    auto sources = getGallerySources();
    if (sources.empty())
        return;
    int cur = getGalleryIndex();
    const auto size = static_cast<long long>(sources.size());
    int next = static_cast<int>(((static_cast<long long>(cur) + step) % size + size) % size);
    setGalleryIndex(next);
    setImagePathA(sources[next]);
    markDirty();
}

} // namespace Canvas
