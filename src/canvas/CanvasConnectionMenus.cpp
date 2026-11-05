#include "CanvasWidgetSupport.h"
#include "app/GenerationOptionPanel.h"
#include "app/PromptCatalogMenu.h"
#include "services/ModelCatalog.h"
#include "app/VectorIcons.h"
#include "app/Localization.h"
#include <QRegularExpression>
#include <QTimer>
#include <QWidgetAction>
#include <QLabel>
#include <QEventLoop>
#include <QScreen>
#include <QWheelEvent>

namespace UI {
namespace {
class ConnectionNodePanel final:public ToolPanelSurface {
public:
    ConnectionNodePanel(QMenu* model,QColor color,QWidget* parent):ToolPanelSurface(parent,12),root(model),current(model),accent(color){
        setWindowFlags(Qt::Popup|Qt::FramelessWindowHint);setAttribute(Qt::WA_TranslucentBackground);
        setMouseTracking(true);setFocusPolicy(Qt::StrongFocus);
        setProperty("glassBorderless",true);setProperty("testPanelGlass",false);
        auto f=font();f.setPixelSize(13);setFont(f);
    }
    QAction* selection{};
    QPoint port()const{return mapToGlobal(QPoint(10,28));}
    void choose(QAction* action){
        if(!action||!action->isEnabled())return;
        if(action->menu()){current=action->menu();offset=0;hover=-1;fit();update();return;}
        selection=action;hide();
    }
    void exec(QPoint position){
        fit();auto* screen=QGuiApplication::screenAt(position);if(!screen)screen=QGuiApplication::primaryScreen();
        const auto area=screen->availableGeometry();move(std::clamp(position.x(),area.left()+8,area.right()-width()-8),std::clamp(position.y(),area.top()+8,area.bottom()-height()-8));
        QEventLoop loop;closed=[&]{loop.quit();};show();raise();activateWindow();setFocus();loop.exec();closed={};
    }
protected:
    void paintEvent(QPaintEvent* event)override {
        ToolPanelSurface::paintEvent(event);
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setFont(font());
        const QRectF body(10,2,width()-14,height()-4);
        p.setBrush(Qt::NoBrush);p.setPen(QPen(accent,2));p.drawRoundedRect(body,12,12);
        p.setPen(QPen(Theme::color(48,73,98),1));p.drawLine(QPointF(24,49),QPointF(width()-18,49));
        auto titleFont=font();titleFont.setBold(true);p.setFont(titleFont);p.setPen(Theme::color(220,232,248));
        p.drawText(QRect(30,7,width()-108,40),Qt::AlignVCenter, current==root?root->title():current->title());
        p.setFont(font());
        p.setPen(QPen(Theme::color(15,23,37),2));p.setBrush(accent);p.drawEllipse(QPointF(10,28),6,6);
        const auto headerButton=[&](QRect rect,IconType icon,int id){
            p.setPen(Qt::NoPen);
            p.setBrush(headerHover==id?(id==0?QColor(153,27,27):Theme::button(QColor(29,77,101))):Theme::button(QColor(24,36,52)));
            p.drawRoundedRect(rect,5,5);
            VectorIcons::get(icon,16,headerHover==id&&id==0?"#ffffff":Theme::primary().name()).paint(&p,rect.adjusted(6,6,-6,-6));
        };
        headerButton(closeRect(),IconType::WinClose,0);
        if(current!=root)headerButton(backRect(),IconType::ChevronLeft,1);
        int y=58-offset;
        const auto actions=visibleActions();
        p.save();p.setClipRect(QRect(18,54,width()-30,height()-64));
        for(int i=0;i<actions.size();++i){
            auto* action=actions[i];if(!action->isVisible())continue;
            if(action->isSeparator()){
                p.setPen(Theme::color(48,73,98));p.drawLine(30,y+4,width()-24,y+4);y+=8;continue;
            }
            const QRect r(24,y,width()-44,38);y+=40;
            p.setPen(Qt::NoPen);p.setBrush(i==hover?Theme::button(QColor(29,77,101)):QColor(Qt::transparent));p.drawRoundedRect(r,6,6);
            action->icon().paint(&p,QRect(40,r.center().y()-10,20,20));
            const auto label=action->text().section('\t',0,0).remove('&');
            const auto badge=action->property("connectionShortcut").toString();
            const int badgeWidth=badge.isEmpty()?0:fontMetrics().horizontalAdvance(badge)+16;
            const int right=width()-32;
            p.setPen(Theme::color(220,232,248));
            const int textWidth=right-74-(badgeWidth?badgeWidth+14:18);
            p.drawText(QRect(74,r.top(),textWidth,r.height()),Qt::AlignVCenter|Qt::AlignLeft,fontMetrics().elidedText(label,Qt::ElideRight,textWidth));
            if(!badge.isEmpty()){
                const QRectF box(right-badgeWidth,r.center().y()-10,badgeWidth,20);
                const auto blue=Theme::primary();auto fill=blue;fill.setAlpha(25);
                p.setBrush(fill);p.setPen(QPen(blue,1));p.drawRoundedRect(box,4,4);p.drawText(box,Qt::AlignCenter,badge);
            }
            if(action->menu()){
                p.setPen(QPen(Theme::primary(),1.5));
                const QPointF c(right-2,r.center().y());p.drawLine(c+QPointF(-3,-4),c+QPointF(1,0));p.drawLine(c+QPointF(1,0),c+QPointF(-3,4));
            }
        }
        p.restore();
    }
    void mouseMoveEvent(QMouseEvent* e)override{
        if(dragging&&(e->buttons()&Qt::LeftButton)){move(e->globalPosition().toPoint()-dragOffset);return;}
        dragging=false;
        const auto point=e->position().toPoint();
        const int next=hit(point),button=closeRect().contains(point)?0:current!=root&&backRect().contains(point)?1:-1;
        if(next!=hover||button!=headerHover){hover=next;headerHover=button;update();}
        setCursor(button>=0||hover>=0?Qt::PointingHandCursor:dragRect().contains(point)?Qt::SizeAllCursor:Qt::ArrowCursor);
    }
    void leaveEvent(QEvent*)override{hover=-1;headerHover=-1;update();}
    void mousePressEvent(QMouseEvent* e)override{
        if(!rect().contains(e->position().toPoint())){hide();return;}
        if(e->button()!=Qt::LeftButton)return;
        if(closeRect().contains(e->position().toPoint())){hide();return;}
        if(current!=root&&backRect().contains(e->position().toPoint())){back();return;}
        if(dragRect().contains(e->position().toPoint())){dragging=true;dragOffset=e->globalPosition().toPoint()-pos();return;}
        const int index=hit(e->position().toPoint());if(index>=0)choose(visibleActions()[index]);
    }
    void mouseReleaseEvent(QMouseEvent*)override{dragging=false;}
    void keyPressEvent(QKeyEvent* e)override{
        if(e->key()==Qt::Key_Escape){if(current!=root)back();else hide();return;}
        if(e->key()==Qt::Key_Return||e->key()==Qt::Key_Enter){if(hover>=0)choose(visibleActions()[hover]);return;}
        const auto actions=visibleActions();
        if(e->key()==Qt::Key_Down||e->key()==Qt::Key_Up){
            const int step=e->key()==Qt::Key_Down?1:-1;
            for(int n=0;n<actions.size();++n){hover=(hover+step+actions.size())%actions.size();if(!actions[hover]->isSeparator()&&actions[hover]->isVisible())break;}update();return;
        }
        if(e->modifiers()==Qt::NoModifier&&e->key()>=Qt::Key_1&&e->key()<=Qt::Key_9){
            for(auto* action:actions)if(action->text().startsWith(QString("&%1.").arg(e->key()-Qt::Key_0))){choose(action);return;}
        }
        e->accept();
    }
    void wheelEvent(QWheelEvent* e)override{offset=std::clamp(offset-(e->angleDelta().y()>0?40:-40),0,std::max(0,contentHeight()-(height()-68)));update();e->accept();}
    void hideEvent(QHideEvent*)override{dragging=false;headerHover=-1;if(closed)closed();}
private:
    QMenu* root;QMenu* current;QColor accent;int hover{-1},headerHover{-1},offset{};bool dragging{};QPoint dragOffset;std::function<void()> closed;
    QRect closeRect()const{return {width()-40,14,28,28};}
    QRect backRect()const{return {width()-72,14,28,28};}
    QRect dragRect()const{return {24,8,width()-70,40};}
    QList<QAction*> visibleActions()const{QList<QAction*> result;for(auto* action:current->actions())if(action->isVisible()&&!qobject_cast<QWidgetAction*>(action))result.append(action);return result;}
    int contentHeight()const{int height=0;for(auto* a:visibleActions())height+=a->isSeparator()?8:40;return height;}
    void fit(){auto* screen=QGuiApplication::screenAt(pos());if(!screen)screen=QGuiApplication::primaryScreen();resize(414,std::min(contentHeight()+68,screen->availableGeometry().height()-20));setProperty("glassSurfaceRect",QRectF(10,2,width()-14,height()-4));}
    void back(){if(auto* parent=qobject_cast<QMenu*>(current->parentWidget()))current=parent;else current=root;offset=0;hover=-1;fit();update();}
    int hit(QPoint point)const{if(point.y()<54||point.y()>height()-10)return -1;int y=58-offset;const auto actions=visibleActions();for(int i=0;i<actions.size();++i){auto* a=actions[i];const int h=a->isSeparator()?8:40;if(!a->isSeparator()&&QRect(24,y,width()-44,38).contains(point))return i;y+=h;}return -1;}
};
class ConnectionMenuKeys final:public QObject {
public:
    std::function<bool(QKeyEvent*,bool)> handle;
    QWidget* panel{};
    explicit ConnectionMenuKeys(QObject* parent):QObject(parent){qApp->installEventFilter(this);}
    ~ConnectionMenuKeys()override{qApp->removeEventFilter(this);}
protected:
    bool eventFilter(QObject*,QEvent* event)override{
        if(event->type()==QEvent::MouseButtonPress&&panel&&panel->isVisible()){
            const auto point=panel->mapFromGlobal(static_cast<QMouseEvent*>(event)->globalPosition().toPoint());
            if(!panel->rect().contains(point)){panel->hide();return true;}
        }
        if(event->type()!=QEvent::KeyPress&&event->type()!=QEvent::ShortcutOverride)return false;
        auto* key=static_cast<QKeyEvent*>(event);
        if(handle&&handle(key,event->type()==QEvent::KeyPress)){key->accept();return true;}
        if(event->type()==QEvent::ShortcutOverride){key->accept();return true;}
        return false;
    }
};
}

void CanvasWidget::addNodeAndConnect(Canvas::NodeKind kind, const Canvas::Point2D &worldPos,
                                     Canvas::EntityId fromNodeId, const std::string &fromPortId) {
    auto fromNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(m_scene.getEntity(fromNodeId));
    if (!fromNode)
        return;
    const auto *fromPort = fromNode->findPort(fromPortId);
    if (!fromPort)
        return;

    Canvas::EntityId newId = m_scene.generateId();
    auto newNode = Canvas::NodeFactory::createNode(kind, newId, worldPos.x, worldPos.y);
    if (!newNode)
        return;

    // Adapt RerouteDot's port type to match source wire type
    if (kind == Canvas::NodeKind::RerouteDot) {
        newNode =
            Canvas::NodeFactory::createRerouteDotNode(newId, worldPos.x, worldPos.y, fromPort->dataType);
    }

    // Align new node to input socket: horizontally start at worldPos.x, vertically center socket around
    // worldPos.y
    float socketYOffset = 30.0f;
    std::string targetPortId;

    // Priority mappings by node kind and source type
    if (fromPort->dataType == Canvas::PortDataType::Text) {
        if (kind == Canvas::NodeKind::ImageEditor)
            targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::ImageOutput)
            targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::PromptProcessor)
            targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::PromptAnalyzer)
            targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::PromptSanitizer)
            targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::Translator)
            targetPortId = "in_source";
        else if (kind == Canvas::NodeKind::GeminiChat)
            targetPortId = "in_query";
        else if (kind == Canvas::NodeKind::ImageSequenceGenerator)
            targetPortId = "in_prompts";
        else if (kind == Canvas::NodeKind::PromptSequenceEditor)
            targetPortId = "in_sequence";
        else if (kind == Canvas::NodeKind::Note)
            targetPortId = "in_prompt_data";
        else if (kind == Canvas::NodeKind::ThreeDGenerator)
            targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::ThreeDViewer)
            targetPortId = "in_url";
        else if (kind == Canvas::NodeKind::ComfyWorkflow)
            targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::ScriptViewer)
            targetPortId = "in_script";
        else if (kind == Canvas::NodeKind::ScriptGenerator)
            targetPortId = "in_idea";
        else if (kind == Canvas::NodeKind::VideoOutput)
            targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::VideoPromptProcessor)
            targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::CharacterGenerator)
            targetPortId = "in_concept";
        else if (kind == Canvas::NodeKind::CharacterCard)
            targetPortId = "in_style";
        else if (kind == Canvas::NodeKind::DataReader)
            targetPortId = "in_data";
        else if (kind == Canvas::NodeKind::RerouteDot)
            targetPortId = "in";
    } else if (fromPort->dataType == Canvas::PortDataType::Image || fromPort->dataType == Canvas::PortDataType::Svg) {
        if (kind == Canvas::NodeKind::ImageEditor)
            targetPortId = "in_image_a";
        else if (kind == Canvas::NodeKind::ImageInput)
            targetPortId = "in_image";
        else if (kind == Canvas::NodeKind::ImageAnalyzer)
            targetPortId = "in_image";
        else if (kind == Canvas::NodeKind::BatchPrepare)
            targetPortId = "in_image";
        else if (kind == Canvas::NodeKind::ThreeDGenerator)
            targetPortId = "in_front";
        else if (kind == Canvas::NodeKind::CharacterCard)
            targetPortId = "in_avatar";
        else if (kind == Canvas::NodeKind::CharacterAnalyzer)
            targetPortId = "in_avatar";
        else if (kind == Canvas::NodeKind::ComfyWorkflow)
            targetPortId = "in_image_a";
        else if (kind == Canvas::NodeKind::ImageSequenceGenerator)
            targetPortId = "in_images";
        else if (kind == Canvas::NodeKind::GeminiChat)
            targetPortId = "in_context_image";
        else if (kind == Canvas::NodeKind::MediaViewer)
            targetPortId = "in_media";
        else if (kind == Canvas::NodeKind::VideoOutput)
            targetPortId = "in_init_frame";
        else if (kind == Canvas::NodeKind::VideoEditor)
            targetPortId = "in_clip_a";
        else if (kind == Canvas::NodeKind::DataReader)
            targetPortId = "in_data";
        else if (kind == Canvas::NodeKind::RerouteDot)
            targetPortId = "in";
    } else if (fromPort->dataType == Canvas::PortDataType::Model3D) {
        if (kind == Canvas::NodeKind::ThreeDViewer)
            targetPortId = "in_model";
        else if (kind == Canvas::NodeKind::DataReader)
            targetPortId = "in_data";
        else if (kind == Canvas::NodeKind::RerouteDot)
            targetPortId = "in";
    }

    // Fallback: search for first input port that can connect
    if (targetPortId.empty()) {
        for (const auto &p : newNode->getPorts()) {
            if (p.direction == Canvas::PortDirection::Input &&
                (p.dataType == fromPort->dataType || p.dataType == Canvas::PortDataType::Any)) {
                targetPortId = p.id;
                break;
            }
        }
    }

    // Align new node to input socket: horizontally start at worldPos.x + 20, vertically align target socket
    // to worldPos.y
    if (!targetPortId.empty()) {
        if (const auto *p = newNode->findPort(targetPortId)) {
            socketYOffset = p->localPos.y;
        }
    }

    auto bounds = newNode->getBounds();
    bounds.x = worldPos.x + 20.0f;
    bounds.y = worldPos.y - socketYOffset;
    newNode->setBounds(bounds);

    m_scene.clearSelection();
    newNode->setSelected(true);

    std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = {newNode};
    m_commandHistory.executeCommand(
        std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(ents)));

    Commands::ChangeConnectionsCommand::Connections addedConns;
    if (!targetPortId.empty() && m_scene.canConnect(fromNodeId, fromPortId, newId, targetPortId)) {
        addedConns.push_back(std::make_shared<Canvas::ConnectionEntity>(
            m_scene.generateConnectionId(), fromNodeId, fromPortId, newId, targetPortId, fromPort->dataType));
    }

    if (!addedConns.empty()) {
        m_commandHistory.executeCommand(std::make_unique<Commands::ChangeConnectionsCommand>(
            &m_scene, Commands::ChangeConnectionsCommand::Connections{}, std::move(addedConns),
            "Connect New Node"));
        if (kind == Canvas::NodeKind::ImageEditor) {
            syncEditorConnections(newNode);
        }
    }

    m_isConnecting = false;
    m_detachedConnection.reset();
    setCursor(Qt::ArrowCursor);

    Services::AudioService::instance().playSound(Services::SoundEffect::WireConnect);
    emit statusMessageChanged(QString("Added and connected %1 node")
                                  .arg(QString::fromStdString(Canvas::NodeEntity::getNodeKindName(kind))));
    update();
}

void CanvasWidget::showConnectionQuickAddMenu(const QPoint &screenPos, const Canvas::Point2D &worldPos,
                                              Canvas::EntityId fromNodeId, const std::string &fromPortId,
                                              Canvas::PortDataType fromType) {
    QMenu menu(this);
    menu.setTitle(UI::I18n::Controller::instance().language()=="RU"?"Соединительное меню":"Connection menu");
    menu.setFixedWidth(360);
    const auto wire=Canvas::NodePort::getPortColor(fromType);
    const auto accent=QColor::fromRgbF(wire.x,wire.y,wire.z,wire.w);
    menu.setProperty("menuBorderColor",accent);
    menu.setProperty("shortcutBadges",true);

    // Accent color based on connection data type (matching React original app)
    QString borderColor = "#06b6d4"; // cyan-500 (Text)
    QString glowColor = "rgba(6, 182, 212, 0.35)";
    if (fromType == Canvas::PortDataType::Image || fromType == Canvas::PortDataType::Svg) {
        borderColor = "#10b981"; // emerald-500 (Image)
        glowColor = "rgba(16, 185, 129, 0.35)";
    } else if (fromType == Canvas::PortDataType::Model3D) {
        borderColor = "#f59e0b"; // amber-500 (3D)
        glowColor = "rgba(245, 158, 11, 0.35)";
    }

    menu.setStyleSheet(QString("QMenu {"
                               "  background-color: #111827;"
                               "  color: #f3f4f6;"
                               "  border: 2px dashed %1;"
                               "  border-radius: 12px;"
                               "  padding: 6px;"
                               "  font-size: 13px;"
                               "}"
                               "QMenu::item {"
                               "  padding: 8px 24px 8px 12px;"
                               "  border-radius: 8px;"
                               "  margin: 2px 2px;"
                               "}"
                               "QMenu::item:selected {"
                               "  background-color: #0284c7;"
                               "  color: #ffffff;"
                               "}"
                               "QMenu::separator {"
                               "  height: 1px;"
                               "  background: #374151;"
                               "  margin: 6px 4px;"
                               "}")
                           .arg(borderColor));

    struct QuickOption {
        QString hotkeyPrefix;
        QString title;
        QString shortcut;
        Canvas::NodeKind kind;
    };

    std::vector<QuickOption> quickOptions;

    if (fromType == Canvas::PortDataType::Text) {
        quickOptions = {
            {"&1. ", "⚡ AI Image Editor", "Shift+I", Canvas::NodeKind::ImageEditor},
            {"&2. ", "🎨 Image Output", "O", Canvas::NodeKind::ImageOutput},
            {"&3. ", "⚙️ Prompt Processor", "P", Canvas::NodeKind::PromptProcessor},
            {"&4. ", "📊 Prompt Analyzer", "A", Canvas::NodeKind::PromptAnalyzer},
            {"&5. ", "🛡️ Prompt Sanitizer", "Ctrl+Alt+S", Canvas::NodeKind::PromptSanitizer},
            {"&6. ", "🌐 Translator", "L", Canvas::NodeKind::Translator},
            {"&7. ", "💬 Gemini Chat", "G", Canvas::NodeKind::GeminiChat},
            {"&8. ", "📜 Prompt Sequence Editor", "Shift+Q", Canvas::NodeKind::PromptSequenceEditor},
            {"&9. ", "• Reroute Dot", "R", Canvas::NodeKind::RerouteDot},
        };
    } else if (fromType == Canvas::PortDataType::Image || fromType == Canvas::PortDataType::Svg) {
        quickOptions = {
            {"&1. ", "⚡ AI Image Editor", "Shift+I", Canvas::NodeKind::ImageEditor},
            {"&2. ", "Image Input", "I", Canvas::NodeKind::ImageInput},
            {"&3. ", "🔍 Image Analyzer", "Shift+A", Canvas::NodeKind::ImageAnalyzer},
            {"&4. ", "🗂️ Batch Prepare (3D)", "Shift+B", Canvas::NodeKind::BatchPrepare},
            {"&5. ", "🧊 3D Generation", "Shift+T", Canvas::NodeKind::ThreeDGenerator},
            {"&6. ", "🎞️ Image Sequence Generator", "", Canvas::NodeKind::ImageSequenceGenerator},
            {"&7. ", "⚡ ComfyUI Workflow", "Shift+U", Canvas::NodeKind::ComfyWorkflow},
            {"&8. ", "👁️ Data Reader", "Shift+R", Canvas::NodeKind::DataReader},
            {"&9. ", "• Reroute Dot", "R", Canvas::NodeKind::RerouteDot},
        };
    } else if (fromType == Canvas::PortDataType::Model3D) {
        quickOptions = {
            {"&1. ", "📦 3D Viewer", "Shift+D", Canvas::NodeKind::ThreeDViewer},
            {"&2. ", "👁️ Data Reader", "Shift+R", Canvas::NodeKind::DataReader},
            {"&3. ", "• Reroute Dot", "R", Canvas::NodeKind::RerouteDot},
        };
    } else {
        quickOptions = {
            {"&1. ", "⚡ AI Image Editor", "Shift+I", Canvas::NodeKind::ImageEditor},
            {"&2. ", "👁️ Data Reader", "Shift+R", Canvas::NodeKind::DataReader},
            {"&3. ", "• Reroute Dot", "R", Canvas::NodeKind::RerouteDot},
        };
    }

    for (const auto &opt : quickOptions) {
        QString label = opt.hotkeyPrefix + opt.title;
        if (!opt.shortcut.isEmpty()) {
            label += QString("\t[%1]").arg(opt.shortcut);
        }
        auto* action=menu.addAction(label, [this, opt, worldPos, fromNodeId, fromPortId]() {
            addNodeAndConnect(opt.kind, worldPos, fromNodeId, fromPortId);
        });
        action->setProperty("connectionShortcut",opt.shortcut);
    }

    menu.addSeparator();

    // All Available Nodes submenu
    QMenu *allSub = new QMenu("➕ All Available Nodes", &menu);
    menu.addMenu(allSub);
    allSub->setStyleSheet(menu.styleSheet());

    allSub->addAction("⚡ AI Image Editor", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::ImageEditor, worldPos, fromNodeId, fromPortId);
    });
    allSub->addSeparator();

    // Input
    QMenu *inSub = new QMenu("📥 Input Nodes", allSub);
    allSub->addMenu(inSub);
    inSub->setStyleSheet(menu.styleSheet());
    inSub->addAction("📝 Text Input", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::TextInput, worldPos, fromNodeId, fromPortId);
    });
    inSub->addAction("📥 Image Input", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::ImageInput, worldPos, fromNodeId, fromPortId);
    });
    inSub->addAction("🎬 Media Viewer", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::MediaViewer, worldPos, fromNodeId, fromPortId);
    });
    inSub->addAction("📜 Prompt Sequence Editor", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::PromptSequenceEditor, worldPos, fromNodeId, fromPortId);
    });

    // Processing
    QMenu *procSub = new QMenu("⚡ Processing & Analysis", allSub);
    allSub->addMenu(procSub);
    procSub->setStyleSheet(menu.styleSheet());
    procSub->addAction("⚙️ Prompt Processor", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::PromptProcessor, worldPos, fromNodeId, fromPortId);
    });
    procSub->addAction("📽️ Video Prompt Processor", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::VideoPromptProcessor, worldPos, fromNodeId, fromPortId);
    });
    procSub->addAction("🔍 Image Analyzer", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::ImageAnalyzer, worldPos, fromNodeId, fromPortId);
    });
    procSub->addAction("📊 Prompt Analyzer", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::PromptAnalyzer, worldPos, fromNodeId, fromPortId);
    });
    procSub->addAction("🛡️ Prompt Sanitizer", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::PromptSanitizer, worldPos, fromNodeId, fromPortId);
    });

    // Character
    QMenu *charSub = new QMenu("👤 Character Studio", allSub);
    allSub->addMenu(charSub);
    charSub->setStyleSheet(menu.styleSheet());
    charSub->addAction("👤 Character Card", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::CharacterCard, worldPos, fromNodeId, fromPortId);
    });
    charSub->addAction("🧙 Character Generator", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::CharacterGenerator, worldPos, fromNodeId, fromPortId);
    });
    charSub->addAction("🔎 Character Analyzer", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::CharacterAnalyzer, worldPos, fromNodeId, fromPortId);
    });
    charSub->addAction("🧍 Pose Creator", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::PoseCreator, worldPos, fromNodeId, fromPortId);
    });

    // Output
    QMenu *outSub = new QMenu("🎨 Output & Generation", allSub);
    allSub->addMenu(outSub);
    outSub->setStyleSheet(menu.styleSheet());
    outSub->addAction("🎨 Image Output", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::ImageOutput, worldPos, fromNodeId, fromPortId);
    });
    outSub->addAction("🎥 Video Output", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::VideoOutput, worldPos, fromNodeId, fromPortId);
    });
    outSub->addAction("🎞️ Image Sequence Generator", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::ImageSequenceGenerator, worldPos, fromNodeId, fromPortId);
    });

    // AI & Advanced
    QMenu *aiSub = new QMenu("🤖 AI & Creative Tools", allSub);
    allSub->addMenu(aiSub);
    aiSub->setStyleSheet(menu.styleSheet());
    aiSub->addAction("🌐 Translator", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::Translator, worldPos, fromNodeId, fromPortId);
    });
    aiSub->addAction("💬 Gemini Chat", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::GeminiChat, worldPos, fromNodeId, fromPortId);
    });
    aiSub->addAction("📜 Script Generator", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::ScriptGenerator, worldPos, fromNodeId, fromPortId);
    });
    aiSub->addAction("📄 Script Viewer", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::ScriptViewer, worldPos, fromNodeId, fromPortId);
    });
    aiSub->addAction("✂️ Video Editor", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::VideoEditor, worldPos, fromNodeId, fromPortId);
    });
    aiSub->addAction("🧊 3D Generation", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::ThreeDGenerator, worldPos, fromNodeId, fromPortId);
    });
    aiSub->addAction("📦 3D Viewer", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::ThreeDViewer, worldPos, fromNodeId, fromPortId);
    });
    aiSub->addAction("🗂️ Batch Prepare", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::BatchPrepare, worldPos, fromNodeId, fromPortId);
    });
    aiSub->addAction("👁️ Data Reader", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::DataReader, worldPos, fromNodeId, fromPortId);
    });
    aiSub->addAction("⚡ ComfyUI Workflow", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::ComfyWorkflow, worldPos, fromNodeId, fromPortId);
    });

    allSub->addSeparator();
    allSub->addAction("📌 Note", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::Note, worldPos, fromNodeId, fromPortId);
    });
    allSub->addAction("• Reroute Dot", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::RerouteDot, worldPos, fromNodeId, fromPortId);
    });

    const auto prepareModel = [](QMenu *surface) {
        surface->setFixedWidth(360);
        surface->setProperty("shortcutBadges",true);
        const QRegularExpression symbols("^((?:&[0-9]+\\.\\s*)?)[^\\p{L}\\p{N}&]*");
        auto title=surface->title();title.replace(symbols,"\\1");surface->setTitle(title);
        for(auto* action:surface->actions()){
            if(action->isSeparator())continue;
            auto text=action->text();text.replace(symbols,"\\1");action->setText(text);
            const QHash<QString,QString> shortcuts={
                {"AI Image Editor","Shift+I"},{"Image Input","I"},{"Image Output","O"},
                {"Image Analyzer","Shift+A"},{"Batch Prepare","Shift+B"},{"3D Generation","Shift+T"},
                {"3D Viewer","Shift+D"},{"Prompt Processor","P"},{"Prompt Analyzer","A"},
                {"Prompt Sanitizer","Ctrl+Alt+S"},{"Translator","L"},{"Gemini Chat","G"},
                {"Prompt Sequence Editor","Shift+Q"},{"ComfyUI Workflow","Shift+U"},{"Data Reader","Shift+R"},
                {"Note","N"},{"Reroute Dot","R"},{"Text Input","T"},{"Media Viewer","M"},
                {"Video Output","Shift+O"},{"Video Prompt Processor","Shift+P"},{"Video Editor","E"},
                {"Script Generator","Shift+G"},{"Character Card","Ctrl+Shift+C"},
                {"Character Analyzer","Ctrl+Shift+A"},{"Pose Creator","Shift+K"}};
            if(!action->menu()&&!action->property("connectionShortcut").isValid()){
                const auto label=text.section('\t',0,0);
                if(shortcuts.contains(label))action->setProperty("connectionShortcut",shortcuts.value(label));
            }
            IconType icon=IconType::Document;
            if(text.contains("Image"))icon=text.contains("Editor")?IconType::Camera:IconType::Image;
            if(text.contains("Analyzer"))icon=IconType::Search;
            if(text.contains("Processor"))icon=IconType::SettingsGear;
            if(text.contains("Sanitizer"))icon=IconType::ClearCacheBroom;
            if(text.contains("Sequence"))icon=IconType::Stack;
            if(text.contains("3D")||text.contains("Batch"))icon=IconType::Cube3D;
            if(text.contains("Translator"))icon=IconType::LetterA;
            if(text.contains("Chat"))icon=IconType::Lines;
            if(text.contains("ComfyUI"))icon=IconType::GenerationBolt;
            if(text.contains("Data Reader"))icon=IconType::Eye;
            if(text.contains("Reroute"))icon=IconType::RerouteFast;
            if(text.contains("Media")||text.contains("Video"))icon=IconType::VideoPlay;
            if(text.contains("Character")||text.contains("Pose"))icon=IconType::User;
            if(text.contains("Text"))icon=IconType::LetterT;
            if(text.contains("Script"))icon=IconType::TerminalConsole;
            if(text.contains("Note"))icon=IconType::PromptDoc;
            if(action->menu())icon=IconType::Folder;
            action->setIcon(VectorIcons::get(icon,24,UI::Theme::primary().name()));
        }
    };
    prepareModel(&menu);
    for (auto *child : menu.findChildren<QMenu *>())
        prepareModel(child);
    ConnectionNodePanel panel(&menu,accent,this);
    // No canvas glass here: its GPU pass sits beneath the dock widgets, which then show through the popup.
    setProperty("connectionMenuActive",true);
    ConnectionMenuKeys keys(&menu);
    keys.panel=&panel;
    keys.handle=[this,&menu,&panel](QKeyEvent* key,bool trigger){
        const QKeySequence sequence(QKeyCombination(key->modifiers(),static_cast<Qt::Key>(getNormalizedKey(key))));
        QList<QMenu*> menus{&menu};menus.append(menu.findChildren<QMenu*>());
        for(auto* surface:menus)for(auto* action:surface->actions()){
            const auto shortcut=action->property("connectionShortcut").toString();
            if(!shortcut.isEmpty()&&QKeySequence(shortcut)==sequence){
                if(trigger)panel.choose(action);return true;
            }
        }
        return false;
    };
    QTimer wireAnchor;
    wireAnchor.setInterval(16);
    const auto anchor=[this,&panel]{
        if(!panel.isVisible()||!m_isConnecting)return;
        const QPoint point=panel.port();
        const auto local=mapFromGlobal(point);
        const auto world=m_camera.screenToWorld(float(local.x()),float(local.y()),float(width()),float(height()));
        if(world.x!=m_connectingCurrentWorldPos.x||world.y!=m_connectingCurrentWorldPos.y){m_connectingCurrentWorldPos=world;update();}
    };
    connect(&wireAnchor,&QTimer::timeout,&menu,anchor);
    wireAnchor.start();
    panel.exec(mapToGlobal(screenPos));
    wireAnchor.stop();
    if(panel.selection)panel.selection->trigger();
    setProperty("connectionMenuActive",false);

    // If menu was closed without selecting an action, cancel the pending connection wire
    if (m_isConnecting) {
        m_isConnecting = false;
        finishConnectionGesture();
        setCursor(Qt::ArrowCursor);
        update();
    }
}

} // namespace UI
