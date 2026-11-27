#pragma once
#include <QHash>
#include <QWidget>

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QTableWidget;

namespace MeshFlow::Remote {class RemoteService;}

namespace MeshFlow::Ui {
// Bot Activity: counters and the journal of commands, replies, notifications and connection changes.
class BotActivityPage final : public QWidget {
    Q_OBJECT
public:
    explicit BotActivityPage(Remote::RemoteService& service,QWidget* parent=nullptr);
protected:
    void showEvent(QShowEvent* event) override;
private:
    void refresh();
    void showSelected();

    Remote::RemoteService& m_service;
    QLabel* m_chip=nullptr;
    QHash<QString,QLabel*> m_cards;
    QComboBox* m_filter=nullptr;
    QTableWidget* m_table=nullptr;
    QPlainTextEdit* m_text=nullptr;
};
}
