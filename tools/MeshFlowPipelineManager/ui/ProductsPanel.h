#pragma once
#include "core/ToolDispatcher.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace MeshFlow::Ui {
// Statistics → Products: the store links of the published products, with quick copying,
// opening in the browser and editing.
class ProductsPanel final : public QWidget {
    Q_OBJECT
public:
    explicit ProductsPanel(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    void reload();
    void showProducts(const QJsonArray& products);
protected:
    void showEvent(QShowEvent* event) override;
private:
    void edit(const QJsonObject& product);
    void remove();
    void copyLink();
    void copyAll();
    void open();
    void filter();
    void updateButtons();
    QJsonObject selected() const;

    ToolDispatcher& m_dispatcher;
    QJsonArray m_products;
    QLineEdit* m_filter=nullptr;
    QTableWidget* m_table=nullptr;
    QLabel* m_status=nullptr;
    QPushButton* m_copy=nullptr;
    QPushButton* m_open=nullptr;
    QPushButton* m_edit=nullptr;
    QPushButton* m_remove=nullptr;
    QPushButton* m_all=nullptr;
};
}
