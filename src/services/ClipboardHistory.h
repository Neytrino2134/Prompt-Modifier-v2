#pragma once
#include <QObject>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <QMimeData>
namespace Services {
class ClipboardHistory final : public QObject {
    Q_OBJECT
public:
    explicit ClipboardHistory(QString directory={},bool watch=true,QObject* parent=nullptr);
    QJsonArray entries() const {return m_entries;}
    QString filePath(const QJsonObject& entry) const;
    bool ingest(const QMimeData* data);
    bool restore(const QString& id);
    bool remove(const QStringList& ids);
    QString error() const {return m_error;}
signals:
    void changed();
    void failed(const QString& message);
private:
    QString m_directory,m_error;QJsonArray m_entries;bool m_writable=true,m_restoring=false;
    QByteArray m_restoreToken;
    bool persist();
};
}
