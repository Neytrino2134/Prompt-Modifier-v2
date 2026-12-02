#pragma once
#include "core/ToolDispatcher.h"
#include <QJsonObject>
#include <QTimer>
#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;

namespace MeshFlow::Ui {
// Mesh Check: scores the final MID meshes of the open Blender project and repairs the flawed ones
// (backup, Smart Seams, Final Mesh Retopo, unwrap, revert if not better, ReBake). Every action runs a
// meshcheck.* tool, the same ones agents use.
class MeshCheckPage final : public QWidget {
    Q_OBJECT
public:
    explicit MeshCheckPage(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    bool isBusy() const {return m_running;}
private:
    void check();
    void repair();
    void poll();
    void showResults(const QJsonArray& rows);
    void log(const QString& text);
    ToolDispatcher& m_dispatcher;
    QPushButton* m_check=nullptr;
    QPushButton* m_repair=nullptr;
    QLabel* m_status=nullptr;
    QTableWidget* m_table=nullptr;
    QPlainTextEdit* m_log=nullptr;
    QTimer m_timer;
    bool m_running=false;
};
}
