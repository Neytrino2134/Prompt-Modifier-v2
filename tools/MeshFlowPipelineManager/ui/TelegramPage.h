#pragma once
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

namespace MeshFlow::Remote {class RemoteService;}

namespace MeshFlow::Ui {
// Telegram Bot: connection, access settings and what the notifications contain.
class TelegramPage final : public QWidget {
    Q_OBJECT
public:
    explicit TelegramPage(Remote::RemoteService& service,QWidget* parent=nullptr);
signals:
    void activityRequested();
private:
    bool save(bool showError=true);
    void refresh();
    void loadFields();

    Remote::RemoteService& m_service;
    QLabel* m_chip=nullptr;
    QLabel* m_state=nullptr;
    QLabel* m_message=nullptr;
    QLineEdit* m_token=nullptr;
    QLineEdit* m_user=nullptr;
    QLineEdit* m_chat=nullptr;
    QCheckBox* m_success=nullptr;
    QCheckBox* m_failure=nullptr;
    QCheckBox* m_queue=nullptr;
    QCheckBox* m_details=nullptr;
    QCheckBox* m_live=nullptr;
    QSpinBox* m_interval=nullptr;
    QCheckBox* m_control=nullptr;
    QPushButton* m_start=nullptr;
    QPushButton* m_stop=nullptr;
    QPushButton* m_test=nullptr;
    QPushButton* m_send=nullptr;
    QPushButton* m_open=nullptr;
    QPushButton* m_forget=nullptr;
};
}
