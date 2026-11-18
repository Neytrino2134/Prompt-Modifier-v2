#pragma once
#include <QObject>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <QMimeData>
#include <QDateTime>
namespace Services {
class ClipboardHistory final : public QObject {
    Q_OBJECT
public:
    explicit ClipboardHistory(QString directory={},bool watch=true,QObject* parent=nullptr);
    QJsonArray entries() const {return m_entries;}
    QString filePath(const QJsonObject& entry) const;
    bool ingest(const QMimeData* data);
    // Clipboard watcher entry point: text is stored at once, image decoding / encoding / writing runs in the background.
    void ingestAsync(const QMimeData* data);
    bool restore(const QString& id);
    bool remove(const QStringList& ids);
    bool setPinned(const QString& id,bool pinned);
    bool clear();
    bool setRetention(int maxEntries,int days);
    bool prune(const QDateTime& now=QDateTime::currentDateTimeUtc());
    int maxEntries() const {return m_maxEntries;}
    int maxDays() const {return m_maxDays;}
    QString error() const {return m_error;}
signals:
    void changed();
    void retentionChanged();
    void failed(const QString& message);
private:
    QString m_directory,m_error;QJsonArray m_entries;bool m_writable=true,m_restoring=false;
    QByteArray m_restoreToken;
    int m_maxEntries=500,m_maxDays=7;
    bool m_processingClipboard=false;
    quint32 m_lastClipboardSequence=0;
    QJsonArray retained(const QJsonArray& entries,const QDateTime& now) const;
    bool commitEntries(const QJsonArray& next,const QStringList& created={});
    bool persist();
};
}
