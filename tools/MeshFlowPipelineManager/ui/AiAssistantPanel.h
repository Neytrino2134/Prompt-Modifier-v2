#pragma once
#include <QWidget>

class QLabel;
class QListWidget;

namespace MeshFlow {class ToolDispatcher;}

namespace MeshFlow::Ui {
// Collapsible right-hand panel. No AI provider is connected in v0.1: the panel shows
// the status, the tools an agent would be offered, the folders it would be confined
// to and the live tool-call trace that UI and agent calls share.
class AiAssistantPanel final : public QWidget {
    Q_OBJECT
public:
    explicit AiAssistantPanel(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    void refreshGrantedFolders();
signals:
    void collapseRequested();
private:
    ToolDispatcher& m_dispatcher;
    QLabel* m_folders=nullptr;
    QListWidget* m_trace=nullptr;
};
}
