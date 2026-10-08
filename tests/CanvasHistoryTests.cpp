#include "canvas/CanvasScene.h"
#include "commands/CommandHistory.h"
#include "commands/EntityCommands.h"
#include "commands/ConnectionCommands.h"
#include <QCoreApplication>
#include <iostream>
#include <stdexcept>
static void check(bool value,const char* message) {if(!value)throw std::runtime_error(message);}
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    using namespace Canvas; using namespace Commands;
    try {
        CanvasScene scene; CommandHistory history;
        auto makeNode=[&](EntityId id,float x){auto n=std::make_shared<NodeEntity>(id,NodeKind::Custom,"Fixture",Rect{x,100,360,240});n->addInputPort("in","In",PortDataType::Image);n->addOutputPort("out","Out",PortDataType::Image);scene.addEntity(n);return n;};
        auto a=makeNode(1,0),b=makeNode(2,500),c=makeNode(3,1000);
        auto edge=std::make_shared<ConnectionEntity>(scene.generateConnectionId(),1,"out",2,"in",PortDataType::Image);
        history.executeCommand(std::make_unique<AddConnectionCommand>(&scene,edge));
        check(a->findPort("out")->isConnected && b->findPort("in")->isConnected,"add updates socket flags");
        history.undo();check(scene.getAllConnections().empty() && !a->findPort("out")->isConnected,"undo connection");
        history.redo();check(scene.getConnection(edge->getId())==edge,"redo same connection ID");history.clear();
        auto replacement=std::make_shared<ConnectionEntity>(scene.generateConnectionId(),1,"out",3,"in",PortDataType::Image);
        history.executeCommand(std::make_unique<ChangeConnectionsCommand>(&scene,ChangeConnectionsCommand::Connections{edge},ChangeConnectionsCommand::Connections{replacement}));
        check(!b->findPort("in")->isConnected && c->findPort("in")->isConnected,"rewire updates both inputs");
        history.undo();check(!history.canUndo() && scene.getConnection(edge->getId()) && !scene.getConnection(replacement->getId()),"rewire undone in one step");
        history.redo();check(scene.getConnection(replacement->getId()) && !scene.getConnection(edge->getId()),"rewire redo");history.undo();history.clear();
        auto fanout=scene.addConnection(1,"out",3,"in",PortDataType::Image);
        history.executeCommand(std::make_unique<DeleteConnectionCommand>(&scene,edge));
        check(a->findPort("out")->isConnected && !b->findPort("in")->isConnected,"fan-out output remains connected");history.undo();history.clear();
        scene.select(1);const auto z=a->getZOrder();a->setContentText("preserved content");
        history.executeCommand(std::make_unique<DeleteEntitiesCommand>(&scene,std::vector<std::shared_ptr<CanvasEntity>>{a,b}));
        check(!scene.getEntity(1) && !scene.getEntity(2) && scene.getAllConnections().empty(),"delete removes attached wires");
        history.undo();check(scene.getEntity(1)==a && scene.getAllConnections().size()==2 && a->getContentText()=="preserved content" && a->getZOrder()==z && scene.isSelected(1),"delete undo restores nodes content order selection and all wires");
        history.redo();check(scene.getAllConnections().empty(),"delete redo");history.undo();history.clear();
        history.executeCommand(std::make_unique<MoveEntitiesCommand>(&scene,std::vector<EntityMoveDelta>{{1,{0,100},{70,90}},{2,{500,100},{570,90}}}));
        history.undo();check(a->getBounds().x==0 && b->getBounds().x==500 && !history.canUndo(),"group move one step");history.redo();check(a->getBounds().x==70 && b->getBounds().x==570,"group move redo");history.clear();
        const auto before=a->getBounds();auto after=before;after.width=640;after.height=800;
        history.executeCommand(std::make_unique<ResizeEntityCommand>(&scene,1,before,after));
        check(a->getPortWorldPosition("out").x==710-NodeVisualGeometry::frameInset,"resize socket sync");history.undo();check(a->getBounds().width==360,"resize undo");history.redo();check(a->getBounds().height==800,"resize redo");history.clear();
        history.executeCommand(std::make_unique<CollapseNodeCommand>(&scene,a));history.undo();check(!a->isCollapsed() && a->getBounds().height==800,"collapse undo restores height");history.redo();check(a->isCollapsed(),"collapse redo");history.undo();history.clear();
        const auto size=a->getBounds();
        history.executeCommand(std::make_unique<SetNodeHeaderHiddenCommand>(&scene,a,true));
        check(a->isHeaderHidden() && a->getHeaderHeight()==NodeHeaderLayout::hiddenHeight && a->getBounds().height==size.height && a->getPortWorldPosition("out").y==size.y+(NodeHeaderLayout::hiddenHeight+size.height)/2,"hide preserves bounds and synchronizes sockets");
        history.undo();check(!a->isHeaderHidden() && a->getHeaderHeight()==NodeHeaderLayout(a->getBounds().width).height(),"hide undo");history.redo();check(a->isHeaderHidden(),"hide redo");history.undo();history.clear();
        history.executeCommand(std::make_unique<ChangeConnectionsCommand>(&scene,scene.getConnectionsForNode(1)));
        history.undo();check(scene.getAllConnections().size()==2 && !history.canUndo(),"bulk cut one step");history.redo();check(scene.getAllConnections().empty(),"bulk cut redo");history.undo();
        history.executeCommand(std::make_unique<MoveEntitiesCommand>(&scene,std::vector<EntityMoveDelta>{{1,{70,90},{71,90}}}));check(!history.canRedo(),"new operation truncates redo branch");
        std::cout<<"PASS: node deletion/restoration, group movement, resize, collapse, connect, rewire, disconnect, fan-out flags, bulk cut and redo branches\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
