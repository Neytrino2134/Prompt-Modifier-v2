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

namespace UI {
namespace {
class ConnectionQuickMenu final:public GlassMenu {
public:
    explicit ConnectionQuickMenu(QWidget* parent):GlassMenu(parent){setProperty("connectionMenuCustom",true);}
    ConnectionQuickMenu(const QString& title,QWidget* parent):GlassMenu(title,parent){setProperty("connectionMenuCustom",true);}
protected:
    void paintEvent(QPaintEvent*)override {
        UnifiedMenuStyle::paint(this,property("menuBackdrop").value<QImage>());
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setFont(font());
        for(auto* action:actions()){
            if(!action->isVisible()||qobject_cast<QWidgetAction*>(action))continue;
            auto r=actionGeometry(action).intersected(rect().adjusted(8,0,-8,0));
            if(action->isSeparator()){
                p.setPen(Theme::color(48,73,98));p.drawLine(r.left()+8,r.center().y(),r.right()-8,r.center().y());continue;
            }
            p.setPen(Qt::NoPen);p.setBrush(action==activeAction()?Theme::button(QColor(29,77,101)):QColor(Qt::transparent));
            p.drawRoundedRect(r,5,5);
            action->icon().paint(&p,QRect(r.left()+12,r.center().y()-8,16,16));
            const auto label=action->text().section('\t',0,0).remove('&');
            const auto badge=action->property("connectionShortcut").toString();
            const int badgeWidth=badge.isEmpty()?0:fontMetrics().horizontalAdvance(badge)+16;
            const int right=r.right()-12;
            p.setPen(Theme::color(220,232,248));
            p.drawText(QRect(r.left()+40,r.top(),r.width()-56-(badgeWidth?badgeWidth+12:0),r.height()),Qt::AlignVCenter|Qt::AlignLeft,label);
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
        const auto accent=property("menuBorderColor").value<QColor>();
        p.setBrush(Qt::NoBrush);p.setPen(QPen(accent,2));p.drawRoundedRect(QRectF(rect()).adjusted(1,1,-1,-1),10,10);
    }
};
class ConnectionMenuKeys final:public QObject {
public:
    std::function<bool(QKeyEvent*,bool)> handle;
    explicit ConnectionMenuKeys(QObject* parent):QObject(parent){qApp->installEventFilter(this);}
    ~ConnectionMenuKeys()override{qApp->removeEventFilter(this);}
protected:
    bool eventFilter(QObject*,QEvent* event)override{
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
    } else if (fromPort->dataType == Canvas::PortDataType::Image) {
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
    ConnectionQuickMenu menu(this);
    menu.setTitle(UI::I18n::Controller::instance().language()=="RU"?"Соединительное меню":"Connection menu");
    menu.setFixedWidth(360);
    const auto wire=Canvas::NodePort::getPortColor(fromType);
    const auto accent=QColor::fromRgbF(wire.x,wire.y,wire.z,wire.w);
    menu.setProperty("menuBorderColor",accent);
    menu.setProperty("shortcutBadges",true);

    // Accent color based on connection data type (matching React original app)
    QString borderColor = "#06b6d4"; // cyan-500 (Text)
    QString glowColor = "rgba(6, 182, 212, 0.35)";
    if (fromType == Canvas::PortDataType::Image) {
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
    } else if (fromType == Canvas::PortDataType::Image) {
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
    QMenu *allSub = new ConnectionQuickMenu("➕ All Available Nodes", &menu);
    menu.addMenu(allSub);
    allSub->setStyleSheet(menu.styleSheet());

    allSub->addAction("⚡ AI Image Editor", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::ImageEditor, worldPos, fromNodeId, fromPortId);
    });
    allSub->addSeparator();

    // Input
    QMenu *inSub = new ConnectionQuickMenu("📥 Input Nodes", allSub);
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
    QMenu *procSub = new ConnectionQuickMenu("⚡ Processing & Analysis", allSub);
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
    QMenu *charSub = new ConnectionQuickMenu("👤 Character Studio", allSub);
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
    QMenu *outSub = new ConnectionQuickMenu("🎨 Output & Generation", allSub);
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
    QMenu *aiSub = new ConnectionQuickMenu("🤖 AI & Creative Tools", allSub);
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

    const auto glassMenu = [this,accent](QMenu *surface) {
        surface->setFixedWidth(360);
        surface->setProperty("menuBorderColor",accent);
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
            action->setIcon(VectorIcons::get(icon,18,UI::Theme::primary().name()));
        }
        surface->setAttribute(Qt::WA_TranslucentBackground);
        surface->setStyleSheet(surface->styleSheet() + " QMenu { background: transparent; }");
        applyGlassSurface(surface, 8.0f);
        PopupMotion::prepareMenu(surface);
    };
    glassMenu(&menu);
    for (auto *child : menu.findChildren<QMenu *>())
        glassMenu(child);
    if(auto* title=menu.findChild<QLabel*>("popupMenuTitle")){
        title->setTextFormat(Qt::RichText);
        title->setText(QString("<span style='color:%1;font-size:16px'>●</span>&nbsp;&nbsp;%2").arg(accent.name(),menu.title().toHtmlEscaped()));
        title->setProperty("i18nKeepText",true);
        title->setStyleSheet("QLabel {background:transparent;color:#a6c9f0;font-weight:600;padding:4px 12px;border-bottom:1px solid #304962;}");
    }

    setProperty("connectionMenuActive",true);
    ConnectionMenuKeys keys(&menu);
    keys.handle=[this,&menu](QKeyEvent* key,bool trigger){
        const QKeySequence sequence(QKeyCombination(key->modifiers(),static_cast<Qt::Key>(getNormalizedKey(key))));
        QList<QMenu*> menus{&menu};menus.append(menu.findChildren<QMenu*>());
        for(auto* surface:menus)for(auto* action:surface->actions()){
            const auto shortcut=action->property("connectionShortcut").toString();
            if(!shortcut.isEmpty()&&QKeySequence(shortcut)==sequence){
                if(trigger){menu.close();action->trigger();}return true;
            }
        }
        return false;
    };
    QTimer wireAnchor;
    wireAnchor.setInterval(16);
    const auto anchor=[this,&menu]{
        if(!menu.isVisible()||!m_isConnecting)return;
        const auto* title=menu.findChild<QLabel*>("popupMenuTitle");
        const QPoint point=title?title->mapToGlobal(QPoint(20,title->height()/2)):menu.mapToGlobal(QPoint(20,22));
        const auto local=mapFromGlobal(point);
        const auto world=m_camera.screenToWorld(float(local.x()),float(local.y()),float(width()),float(height()));
        if(world.x!=m_connectingCurrentWorldPos.x||world.y!=m_connectingCurrentWorldPos.y){m_connectingCurrentWorldPos=world;update();}
    };
    connect(&wireAnchor,&QTimer::timeout,&menu,anchor);
    connect(&menu,&QMenu::aboutToShow,&menu,[&]{QTimer::singleShot(0,&menu,anchor);});
    wireAnchor.start();
    menu.exec(mapToGlobal(screenPos));
    wireAnchor.stop();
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
