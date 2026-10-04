#pragma once
#include "SceneSerializer.h"
#include "../document/ProjectWorkspace.h"
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>

namespace Serialization {
// Native file envelope v1. Imported React records are retained explicitly, never
// presented as a native scene or written back to legacy extensions.
struct NativeFile {
    bool project{false};
    std::optional<Document::ReactDocument> retained;
    std::vector<std::shared_ptr<Document::WorkspaceTab>> tabs;
    QString activeId, error;
    explicit operator bool() const { return error.isEmpty(); }
};
class NativeFormat {
public:
    static QString marker(bool project) { return project ? "prompt-modifier-native-project" : "prompt-modifier-native-canvas"; }
    static QJsonObject envelope(bool project) { return {{"type", marker(project)}, {"version", 1}}; }
    static NativeFile decode(const QJsonObject& root) {
        NativeFile result;
        auto fail = [&](const QString& error) { result.error = error; return std::move(result); };
        const auto type = root[QLatin1String("type")].toString();
        if (type != marker(true) && type != marker(false)) return fail("Неизвестный нативный формат");
        result.project = type == marker(true);
        if (root[QLatin1String("version")].toDouble(-1) != 1) return fail("Неподдерживаемая версия нативного формата");
        if (root.contains("encoding")) {
            if (root[QLatin1String("encoding")].toString() != "retained-react-v1") return fail("Неизвестное представление данных");
            const auto source = Document::ReactDocumentCodec::decode(QJsonDocument(root[QLatin1String("document")].toObject()).toJson());
            if (!source) return fail(source.error);
            if ((source.document->format() == Document::Format::Project) != result.project) return fail("Тип документа не соответствует контейнеру");
            result.retained = source.document; return result;
        }
        QJsonArray records;
        if (result.project) {
            if (!root[QLatin1String("tabs")].isArray() || root[QLatin1String("tabs")].toArray().isEmpty()) return fail("Проект не содержит вкладок");
            records = root[QLatin1String("tabs")].toArray(); result.activeId = root[QLatin1String("activeTabId")].toString();
        } else {
            records.append(QJsonObject{{"id", "canvas"}, {"name", root[QLatin1String("name")].toString("Canvas 1")},
                                       {"canvas", root[QLatin1String("canvas")]}});
            result.activeId = "canvas";
        }
        QSet<QString> ids;
        for (const auto& value : records) {
            const auto record = value.toObject(); auto tab = std::make_shared<Document::WorkspaceTab>();
            tab->id = record[QLatin1String("id")].toString(); tab->name = record[QLatin1String("name")].toString();
            if (tab->id.isEmpty() || ids.contains(tab->id) || !record[QLatin1String("name")].isString()) return fail("Неверные или повторяющиеся ID вкладок");
            ids.insert(tab->id); std::string error;
            if (!SceneSerializer::decode(record[QLatin1String("canvas")].toObject(), *tab->scene, *tab->camera, &error)) return fail(QString::fromStdString(error));
            result.tabs.push_back(tab);
        }
        if (!ids.contains(result.activeId)) return fail("Активная вкладка отсутствует в проекте");
        return result;
    }
    static bool save(const QString& path, const QJsonObject& root, QString* error = nullptr) {
        const auto checked = decode(root);
        if (!checked) { if (error) *error = checked.error; return false; }
        const auto bytes = QJsonDocument(root).toJson(QJsonDocument::Indented); QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
            if (error) *error = file.errorString(); return false;
        }
        if (error) error->clear(); return true;
    }
};
} // namespace Serialization
