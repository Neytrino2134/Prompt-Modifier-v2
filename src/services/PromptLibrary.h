#pragma once
#include <QObject>
#include <QVector>
#include <QJsonObject>
#include <QStringList>
namespace Services {
struct PromptLibraryItem {QString id,parent,name,content;bool folder{false};QJsonObject details;};
class PromptLibrary : public QObject {
    Q_OBJECT
public:
    static PromptLibrary& instance();
    // The catalog's "Workflow Groups" page; canvas groups are saved here.
    static PromptLibrary& workflowGroups();
    explicit PromptLibrary(QString storagePath,QObject* parent=nullptr,bool seedDefaults=true);
    const QVector<PromptLibraryItem>& items() const {return m_items;}
    QString add(QString name,QString content,QString parent={},bool folder=false,QJsonObject details={});
    bool update(const QString& id,QString name,QString content);
    bool remove(const QString& id);
    bool move(const QStringList& ids,const QString& parent);
    bool updateDetails(const QString& id,QString name,QString content,QJsonObject details);
    bool initializeCatalog(const QVector<PromptLibraryItem>& presets);
    bool importFiles(const QStringList& paths,const QString& parent,QJsonObject details={});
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
    bool m_damaged{false},m_catalogInitialized{false};
    QVector<PromptLibraryItem> m_items;
};
}
