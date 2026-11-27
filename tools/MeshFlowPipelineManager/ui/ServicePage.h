#pragma once
#include <QJsonArray>
#include <QPointer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace MeshFlow {class ToolCall;class ToolDispatcher;}

namespace MeshFlow::Ui {
class PackBackupPanel;
// Service: finds backup saves (.blendN) and autosaves (.blendAutosaveN) in the pack
// catalog or any other folder and removes the checked ones.
class ServicePage final : public QWidget {
    Q_OBJECT
public:
    explicit ServicePage(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    bool isBusy() const;
    // The pack selected in the window header, offered as a search folder.
    void setSource(const QString& root);
    // Shows a scan result (also used to preview the page without a scan).
    void showResult(const QJsonObject& data);
private:
    void browse();
    void scan();
    void remove();
    void applyFilter();
    void checkShown(bool checked);
    void openSelected();
    void updateSummary();
    QJsonArray checkedShown() const;

    ToolDispatcher& m_dispatcher;
    PackBackupPanel* m_packs=nullptr;
    QPointer<ToolCall> m_call;
    QString m_source,m_scanned;
    QJsonArray m_files;
    QLineEdit* m_folder=nullptr;
    QCheckBox* m_backups=nullptr;
    QCheckBox* m_autosaves=nullptr;
    QCheckBox* m_sources=nullptr;
    QPushButton* m_catalog=nullptr;
    QPushButton* m_pack=nullptr;
    QPushButton* m_scan=nullptr;
    QPushButton* m_cancel=nullptr;
    QComboBox* m_group=nullptr;
    QLineEdit* m_filter=nullptr;
    QTableWidget* m_table=nullptr;
    QLabel* m_summary=nullptr;
    QLabel* m_status=nullptr;
    QCheckBox* m_permanent=nullptr;
    QPushButton* m_open=nullptr;
    QPushButton* m_delete=nullptr;
};
}
