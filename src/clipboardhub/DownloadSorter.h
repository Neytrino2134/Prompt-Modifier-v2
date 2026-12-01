#pragma once

#include <QJsonObject>
#include <QThread>

namespace ClipboardHubTool {
class DownloadSortWorker;

class DownloadSorter final : public QObject {
    Q_OBJECT
public:
    explicit DownloadSorter(const QString& storage, QObject* parent = nullptr);
    ~DownloadSorter() override;
    void refresh();
    void scanAndSort();
    void moveLastTo(const QString& folder);
    void configure(const QJsonObject& changes);
    void setRule(const QString& format, const QJsonObject& changes);
    void resetRules();

signals:
    void updated(const QJsonObject& state, const QString& error);
    void moved(const QString& path, int count);
    void movedByExplorer(const QString& path, const QString& error);

private:
    QThread m_thread;
    DownloadSortWorker* m_worker;
};
}
