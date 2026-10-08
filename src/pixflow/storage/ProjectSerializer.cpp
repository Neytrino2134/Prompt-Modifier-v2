#include "ProjectSerializer.h"
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSaveFile>

namespace QuickCanvas {

QByteArray ProjectSerializer::serializeDocument(const Document& doc) {
    QJsonObject root;
    root["formatVersion"] = 1;
    root["appName"] = "QuickCanvas";
    root["id"] = doc.getId().toString();
    root["title"] = doc.getTitle();
    root["width"] = doc.getWidth();
    root["height"] = doc.getHeight();
    root["dpi"] = doc.getDpi();
    root["zoom"] = doc.getZoom();
    root["panX"] = doc.getPanOffset().x();
    root["panY"] = doc.getPanOffset().y();
    root["layers"] = doc.getLayerStack().toJson();

    QJsonDocument jsonDoc(root);
    return jsonDoc.toJson(QJsonDocument::Compact);
}

std::shared_ptr<Document> ProjectSerializer::deserializeDocument(const QByteArray& data) {
    QJsonDocument jsonDoc = QJsonDocument::fromJson(data);
    if (!jsonDoc.isObject()) return nullptr;

    QJsonObject root = jsonDoc.object();
    int width = root["width"].toInt(1920);
    int height = root["height"].toInt(1080);
    QString title = root["title"].toString("Скриншот");

    auto doc = std::make_shared<Document>(width, height, title);
    if (root.contains("dpi")) doc->setDpi(root["dpi"].toDouble(96.0));
    if (root.contains("zoom")) doc->setZoom(root["zoom"].toDouble(1.0));
    if (root.contains("panX") && root.contains("panY")) {
        doc->setPanOffset(QPointF(root["panX"].toDouble(), root["panY"].toDouble()));
    }

    if (root.contains("layers")) {
        doc->getLayerStack().fromJson(root["layers"].toArray());
    }

    doc->setModified(false);
    return doc;
}

bool ProjectSerializer::saveProject(const Document& doc, const QString& filePath) {
    QByteArray data = serializeDocument(doc);

    // Atomic save using QSaveFile
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }

    file.write(data);
    return file.commit();
}

std::shared_ptr<Document> ProjectSerializer::loadProject(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return nullptr;
    }

    QByteArray data = file.readAll();
    auto doc = deserializeDocument(data);
    if (doc) {
        doc->setFilePath(filePath);
        QFileInfo fi(filePath);
        doc->setTitle(fi.baseName());
    }
    return doc;
}

} // namespace QuickCanvas
