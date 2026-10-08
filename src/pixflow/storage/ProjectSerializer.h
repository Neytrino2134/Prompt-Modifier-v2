#pragma once

#include <QString>
#include <memory>
#include "../document/Document.h"

namespace QuickCanvas {

class ProjectSerializer {
public:
    static bool saveProject(const Document& doc, const QString& filePath);
    static std::shared_ptr<Document> loadProject(const QString& filePath);

    static QByteArray serializeDocument(const Document& doc);
    static std::shared_ptr<Document> deserializeDocument(const QByteArray& data);
};

} // namespace QuickCanvas
