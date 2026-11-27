#pragma once
#include "core/ToolDispatcher.h"
#include <QJsonArray>
#include <QPointer>
#include <QStringList>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace MeshFlow::Ui {
// Service: removes whole asset packs (with a backup by default) and restores them.
class PackBackupPanel final : public QWidget {
    Q_OBJECT
public:
    explicit PackBackupPanel(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    bool isBusy() const {return m_call!=nullptr;}
    // Reads the packs and the backups again.
    void reload();
    // Shows lists without reading them (also used to preview the panel).
    void showPacks(const QJsonArray& packs);
    void showBackups(const QJsonArray& backups);
protected:
    void showEvent(QShowEvent* event) override;
private:
    void saveSettings();
    void chooseFolder();
    void openBackups();
    void deletePacks();
    void deleteNext();
    void restore();
    void deleteBackup();
    void run(const QString& tool,const QJsonObject& args,const QString& status,std::function<void(const ToolResult&)> done);
    void updateButtons();
    QJsonArray checkedPacks() const;
    QJsonObject selectedBackup() const;

    ToolDispatcher& m_dispatcher;
    QPointer<ToolCall> m_call;
    QJsonArray m_packs,m_backups;
    QStringList m_pending,m_done,m_failed;
    bool m_withBackup=true;
    bool m_listed=false;
    QTableWidget* m_packTable=nullptr;
    QTableWidget* m_backupTable=nullptr;
    QLineEdit* m_folder=nullptr;
    QCheckBox* m_enabled=nullptr;
    QLabel* m_space=nullptr;
    QLabel* m_status=nullptr;
    QPushButton* m_refresh=nullptr;
    QPushButton* m_openPack=nullptr;
    QPushButton* m_delete=nullptr;
    QPushButton* m_restore=nullptr;
    QPushButton* m_remove=nullptr;
    QPushButton* m_cancel=nullptr;
};
}
