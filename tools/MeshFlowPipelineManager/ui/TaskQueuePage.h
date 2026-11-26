#pragma once
#include "core/ToolTypes.h"
#include <QHash>
#include <QStringList>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;

namespace MeshFlow {class ToolDispatcher;}
namespace MeshFlow::Queue {class TaskQueue;}

namespace MeshFlow::Ui {
// Task Queue: pick packs and stages, run them one after another and watch each step.
class TaskQueuePage final : public QWidget {
    Q_OBJECT
public:
    TaskQueuePage(Queue::TaskQueue& queue,ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    // Ticks these packs in the pick list (from Project Status).
    void addPacks(const QStringList& packRoots);
protected:
    void showEvent(QShowEvent* event) override;
private:
    void reloadPacks();
    void refresh();
    void applyOptions();
    void addChecked();
    void startQueue();
    int selectedRow() const;

    Queue::TaskQueue& m_queue;
    ToolDispatcher& m_dispatcher;
    QStringList m_checked;
    QListWidget* m_packs=nullptr;
    QHash<QString,QCheckBox*> m_stages;
    QComboBox* m_preset=nullptr;
    QComboBox* m_lod=nullptr;
    QCheckBox* m_close=nullptr;
    QLabel* m_chip=nullptr;
    QTableWidget* m_table=nullptr;
    QPlainTextEdit* m_log=nullptr;
    QPushButton* m_add=nullptr;
    QPushButton* m_start=nullptr;
    QPushButton* m_pause=nullptr;
    QPushButton* m_stop=nullptr;
    QPushButton* m_retry=nullptr;
    QPushButton* m_remove=nullptr;
    QPushButton* m_up=nullptr;
    QPushButton* m_down=nullptr;
    QPushButton* m_clear=nullptr;
};
}
