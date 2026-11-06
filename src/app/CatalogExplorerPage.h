#pragma once
#include "services/PromptLibrary.h"
#include <QWidget>
#include <QTreeWidget>
#include <QLabel>
#include <QPushButton>
#include <functional>

namespace UI {
class CatalogExplorerPage final : public QWidget {
public:
    CatalogExplorerPage(Services::PromptLibrary& library,QString title,QJsonObject defaults,QWidget* parent=nullptr);
    std::function<void(const Services::PromptLibraryItem&)> selected,activated,addToCanvas;
    std::function<void()> locationChanged;
    void setSearch(const QString& query);
    void refresh();
    void navigate(const QString& folder,bool record=true);
    QString currentFolder() const {return m_folder;}
private:
    QString path(const QString& id) const;
    QStringList selection() const;
    void edit(bool create,bool folder=false);
    void moveSelected();
    void removeItems(const QStringList& ids);
    void importFiles();
    void report(bool ok);
    Services::PromptLibrary& m_library;
    QString m_title,m_folder,m_query;
    QJsonObject m_defaults;
    QTreeWidget *m_tree{},*m_list{};
    QLabel* m_path{};
    QPushButton *m_back{},*m_forward{},*m_up{},*m_move{},*m_edit{},*m_delete{};
    QVector<QString> m_history{QString()};int m_historyIndex=0;
};
}
