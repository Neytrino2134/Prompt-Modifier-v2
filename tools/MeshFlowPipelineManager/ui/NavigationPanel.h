#pragma once
#include <QHash>
#include <QWidget>

class QButtonGroup;
class QPushButton;

namespace MeshFlow::Ui {
// Left navigation: Workspace / Pipeline / System sections from the PipelineCatalog.
class NavigationPanel final : public QWidget {
    Q_OBJECT
public:
    explicit NavigationPanel(QWidget* parent=nullptr);
    void setCurrent(const QString& pageId);
signals:
    void pageRequested(const QString& pageId);
private:
    QButtonGroup* m_group=nullptr;
    QHash<QString,QPushButton*> m_buttons;
};
}
