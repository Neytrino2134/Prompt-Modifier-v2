#pragma once
#include <QDialog>
#include <QJsonObject>
class QTreeWidget;class QTreeWidgetItem;class QLineEdit;class QComboBox;class QPlainTextEdit;class QLabel;class QPushButton;
namespace Services {class ClipboardHistory;}
namespace UI {
class ClipboardHub final : public QDialog {
public:
    explicit ClipboardHub(Services::ClipboardHistory* history);
protected:
    void showEvent(QShowEvent* event) override;
private:
    Services::ClipboardHistory* m_history;
    QTreeWidget* m_list;QLineEdit* m_search;QComboBox *m_type,*m_group;QPlainTextEdit* m_text;QLabel *m_image,*m_status;QPushButton* m_more;int m_limit=100;
    void refresh();void preview();QJsonObject selected() const;
};
}
