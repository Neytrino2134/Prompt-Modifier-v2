#pragma once
#include <QObject>
#include <QVector>
#include <QJsonObject>
namespace Services {
struct PromptLibraryItem {QString id,parent,name,content;bool folder{false};};
class PromptLibrary : public QObject {
    Q_OBJECT
public:
    static PromptLibrary& instance();
    explicit PromptLibrary(QString storagePath,QObject* parent=nullptr);
    const QVector<PromptLibraryItem>& items() const {return m_items;}
    QString add(QString name,QString content,QString parent={},bool folder=false);
    bool update(const QString& id,QString name,QString content);
    bool remove(const QString& id);
    bool importCatalog(const QByteArray& bytes,const QString& parent={});
    QByteArray exportCatalog(const QString& id={}) const;
    QString error() const {return m_error;}
    QVector<PromptLibraryItem> children(const QString& parent={}) const;
signals:
    void changed();
private:
    bool commit(QVector<PromptLibraryItem> items);
    bool valid(const QVector<PromptLibraryItem>& items);
    QString m_path,m_error;
    bool m_damaged{false};
    QVector<PromptLibraryItem> m_items;
};
}
