#pragma once

#include <QJsonObject>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;
namespace ClipboardHubTool { class DownloadSorter; }

namespace UI {
class DownloadSorterPage final : public QWidget {
public:
    explicit DownloadSorterPage(ClipboardHubTool::DownloadSorter* sorter, QWidget* parent = nullptr);

protected:
    void showEvent(QShowEvent* event) override;

private:
    void updateState(const QJsonObject& state, const QString& error);
    void updateFormats();
    void updateHistory();
    QString selectedFormat() const;

    ClipboardHubTool::DownloadSorter* m_sorter;
    QJsonObject m_state;
    QCheckBox *m_enabled, *m_intensive, *m_notify;
    QLineEdit* m_root;
    QLabel* m_status;
    QPushButton* m_scan;
    QTableWidget *m_formats, *m_history;
};
}
