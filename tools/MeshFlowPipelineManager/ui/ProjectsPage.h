#pragma once
#include <QHash>
#include <QIcon>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QCheckBox;
class QComboBox;

namespace MeshFlow {class ToolDispatcher;}

namespace MeshFlow::Ui {
// Project Status: every pack of the library with its stages and publication state; the
// selected pack's state, dates and notes are edited below the table.
class ProjectsPage final : public QWidget {
    Q_OBJECT
public:
    explicit ProjectsPage(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    void scan();      // re-read the library in the background
    void reload();    // show the stored records
signals:
    void sourceRequested(const QString& packRoot);
    void queueRequested(const QStringList& packRoots);
protected:
    void showEvent(QShowEvent* event) override;
private:
    QStringList selectedRoots() const;
    QJsonObject record(const QString& root) const;
    void showSelected();
    void saveSelected();
    QWidget* publishedCell(const QString& root,const QJsonObject& publication,const QString& link);
    QIcon thumbnail(const QString& root,QString* file);

    ToolDispatcher& m_dispatcher;
    QJsonArray m_packs;
    bool m_scanned=false;
    bool m_scanning=false;
    QString m_editing;          // pack shown in the editor
    QHash<QString,QIcon> m_thumbnails; // by file and its modification time
    QLineEdit* m_library=nullptr;
    QPushButton* m_refresh=nullptr;
    QLabel* m_chip=nullptr;
    QLabel* m_summary=nullptr;
    QTableWidget* m_table=nullptr;
    QLabel* m_selected=nullptr;
    QComboBox* m_status=nullptr;
    QComboBox* m_category=nullptr;
    QLineEdit* m_submitted=nullptr;
    QLineEdit* m_published=nullptr;
    QCheckBox* m_excluded=nullptr;
    QPlainTextEdit* m_notes=nullptr;
    QPlainTextEdit* m_stageDetails=nullptr;
    QPushButton* m_save=nullptr;
    QPushButton* m_open=nullptr;
    QPushButton* m_use=nullptr;
    QPushButton* m_enqueue=nullptr;
};
}
