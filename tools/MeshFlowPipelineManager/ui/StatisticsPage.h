#pragma once
#include <QHash>
#include <QJsonArray>
#include <QWidget>

class QLabel;
class QPushButton;
class QTableWidget;

namespace MeshFlow {class ToolDispatcher;}

namespace MeshFlow::Ui {
class BarChart;

// Production statistics of the scanned packs.
class StatisticsPage final : public QWidget {
    Q_OBJECT
public:
    explicit StatisticsPage(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    void reload();
protected:
    void showEvent(QShowEvent* event) override;
private:
    QString csv() const;
    void exportCsv();

    ToolDispatcher& m_dispatcher;
    QJsonArray m_packs;
    QHash<QString,QLabel*> m_cards;
    QLabel* m_note=nullptr;
    QPushButton* m_refresh=nullptr;
    BarChart* m_stages=nullptr;
    BarChart* m_perAsset=nullptr;
    BarChart* m_months=nullptr;
    BarChart* m_publication=nullptr;
    QTableWidget* m_table=nullptr;
};
}
