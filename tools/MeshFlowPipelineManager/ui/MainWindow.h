#pragma once
#include <QHash>
#include <QJsonObject>
#include <QMainWindow>

class QListWidget;
class QSplitter;
class QStackedWidget;
class QToolButton;

namespace MeshFlow {class ToolDispatcher;}

namespace MeshFlow::Ui {
class AiAssistantPanel;
class NavigationPanel;
class PackageBuilderPage;

class MainWindow final : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(ToolDispatcher& dispatcher,bool channelListening,QWidget* parent=nullptr);
    void showPage(const QString& id);
    void bringToFront();
    void onChannelMessage(const QJsonObject& message);
protected:
    void closeEvent(QCloseEvent* event) override;
    void showEvent(QShowEvent* event) override;
private:
    QWidget* createConnectionsExtra(bool channelListening);
    void setAiPanelVisible(bool visible);
    void restoreLayout();
    void saveLayout();
    void resetLayout();

    ToolDispatcher& m_dispatcher;
    NavigationPanel* m_nav=nullptr;
    QStackedWidget* m_stack=nullptr;
    AiAssistantPanel* m_ai=nullptr;
    QSplitter* m_splitter=nullptr;
    QToolButton* m_aiToggle=nullptr;
    PackageBuilderPage* m_packageBuilder=nullptr;
    QListWidget* m_channelLog=nullptr;
    QHash<QString,QWidget*> m_pages;
    QString m_current;
};
}
