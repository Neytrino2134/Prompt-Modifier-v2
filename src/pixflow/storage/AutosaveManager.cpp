#include "AutosaveManager.h"
#include "ProjectSerializer.h"
#include <QStandardPaths>
#include <QDir>
#include <QDateTime>

namespace QuickCanvas {

AutosaveManager::AutosaveManager(DocumentManager* docManager, QObject* parent)
    : QObject(parent), m_docManager(docManager) {
    QString appData = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (appData.isEmpty()) {
        appData = QDir::homePath() + "/AppData/Local/QuickCanvas";
    }
    m_tempProjectsDir = appData + "/TempProjects";
    QDir().mkpath(m_tempProjectsDir);

    m_autosaveTimer.setSingleShot(true);
    m_autosaveTimer.setInterval(3000); // Debounce 3s after changes

    connect(&m_autosaveTimer, &QTimer::timeout, this, &AutosaveManager::autosaveNow);

    if (m_docManager) {
        connect(m_docManager, &DocumentManager::documentAdded, this, [this](int, std::shared_ptr<Document> doc) {
            if (doc) {
                connect(doc.get(), &Document::contentChanged, this, &AutosaveManager::triggerDelayedAutosave, Qt::UniqueConnection);
                triggerDelayedAutosave();
            }
        });
    }
}

void AutosaveManager::start() {
    // Autosave is event-driven + periodic fallback
}

void AutosaveManager::stop() {
    m_autosaveTimer.stop();
    autosaveNow();
}

void AutosaveManager::triggerDelayedAutosave() {
    m_autosaveTimer.start();
}

void AutosaveManager::autosaveNow() {
    if (!m_docManager) return;

    for (const auto& doc : m_docManager->getDocuments()) {
        if (doc && doc->isModified()) {
            saveDocumentTemp(doc);
        }
    }
}

void AutosaveManager::saveDocumentTemp(const std::shared_ptr<Document>& doc) {
    if (!doc) return;

    QString idStr = doc->getId().toString(QUuid::WithoutBraces);
    QString projectFolder = m_tempProjectsDir + "/" + idStr;
    QDir().mkpath(projectFolder);

    QString projectFile = projectFolder + "/document.qcanvas";
    QString thumbFile = projectFolder + "/thumbnail.png";

    ProjectSerializer::saveProject(*doc, projectFile);

    QImage composite = doc->renderComposite();
    if (!composite.isNull()) {
        QImage thumb = composite.scaled(QSize(240, 160), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        thumb.save(thumbFile, "PNG");
    }
}

std::vector<RecentProjectInfo> AutosaveManager::getRecentProjects() const {
    std::vector<RecentProjectInfo> list;
    QDir dir(m_tempProjectsDir);
    QStringList subdirs = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);

    for (const auto& sub : subdirs) {
        QString folder = m_tempProjectsDir + "/" + sub;
        QString qcanvasPath = folder + "/document.qcanvas";
        QString thumbPath = folder + "/thumbnail.png";

        if (QFile::exists(qcanvasPath)) {
            QFileInfo fi(qcanvasPath);
            RecentProjectInfo info;
            info.filePath = qcanvasPath;
            info.thumbnailPath = thumbPath;
            info.timestamp = fi.lastModified();
            info.title = sub;
            list.push_back(info);
        }
    }

    return list;
}

void AutosaveManager::cleanOldProjects(int keepDays) {
    if (keepDays <= 0) return;

    QDir dir(m_tempProjectsDir);
    QStringList subdirs = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QDateTime threshold = QDateTime::currentDateTime().addDays(-keepDays);

    for (const auto& sub : subdirs) {
        QString folder = m_tempProjectsDir + "/" + sub;
        QFileInfo fi(folder);
        if (fi.lastModified() < threshold) {
            QDir(folder).removeRecursively();
        }
    }
}

} // namespace QuickCanvas
