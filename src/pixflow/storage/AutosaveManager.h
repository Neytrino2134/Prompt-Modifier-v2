#pragma once

#include <QObject>
#include <QTimer>
#include <QString>
#include <vector>
#include <memory>
#include "../document/DocumentManager.h"

namespace QuickCanvas {

struct RecentProjectInfo {
    QString filePath;
    QString thumbnailPath;
    QString title;
    QDateTime timestamp;
    QSize dimensions;
};

class AutosaveManager : public QObject {
    Q_OBJECT

public:
    explicit AutosaveManager(DocumentManager* docManager, QObject* parent = nullptr);
    ~AutosaveManager() override = default;

    void start();
    void stop();
    void autosaveNow();

    std::vector<RecentProjectInfo> getRecentProjects() const;
    void cleanOldProjects(int keepDays = 7);

private:
    void triggerDelayedAutosave();
    void saveDocumentTemp(const std::shared_ptr<Document>& doc);

    DocumentManager* m_docManager;
    QTimer m_autosaveTimer;
    QString m_tempProjectsDir;
};

} // namespace QuickCanvas
