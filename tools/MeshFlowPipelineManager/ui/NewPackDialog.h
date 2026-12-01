#pragma once
#include "core/ToolDispatcher.h"
#include <QDialog>
#include <QPointer>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;

namespace MeshFlow::Ui {
// "New pack": number, name, category, folder and the source ZIP (browsed or dropped).
// Runs projects.create_pack and, if chosen, blender.prepare_pack.
class NewPackDialog final : public QDialog {
    Q_OBJECT
public:
    explicit NewPackDialog(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    // The pack created by this dialog; empty when none was.
    QString createdRoot() const {return m_root;}
    void setArchive(const QString& zipPath);
    void reject() override;
protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
private:
    void create();
    void prepare();
    void updateFolder();
    void setBusy(bool busy,const QString& text={});
    void showError(const QString& text);
    void highlightDrop(bool on);

    ToolDispatcher& m_dispatcher;
    QString m_library;
    QString m_zip;
    QString m_root;
    bool m_busy=false;
    bool m_folderEdited=false;
    QString m_suggestedName;     // taken from the ZIP; replaced by the next one
    QSpinBox* m_number=nullptr;
    QLineEdit* m_name=nullptr;
    QComboBox* m_category=nullptr;
    QLineEdit* m_folder=nullptr;
    QLabel* m_drop=nullptr;
    QPushButton* m_browse=nullptr;
    QCheckBox* m_prepare=nullptr;
    QLabel* m_status=nullptr;
    QProgressBar* m_progress=nullptr;
    QPushButton* m_create=nullptr;
    QPushButton* m_close=nullptr;
};
}
