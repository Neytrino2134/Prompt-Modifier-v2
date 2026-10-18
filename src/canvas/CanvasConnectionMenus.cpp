#include "CanvasWidgetSupport.h"
#include "app/GenerationOptionPanel.h"
#include "app/PromptCatalogMenu.h"
#include "services/ModelCatalog.h"
#include "app/VectorIcons.h"
#include "app/Localization.h"
#include <QRegularExpression>
#include <QTimer>

namespace UI {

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
    GlassMenu menu(this);
    menu.setTitle(UI::I18n::Controller::instance().language()=="RU"?"Соединительное меню":"Connection menu");
    menu.setMinimumWidth(420);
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
            {"&5. ", "🛡️ Prompt Sanitizer", "", Canvas::NodeKind::PromptSanitizer},
            {"&6. ", "🌐 Translator", "L", Canvas::NodeKind::Translator},
            {"&7. ", "💬 Gemini Chat", "", Canvas::NodeKind::GeminiChat},
            {"&8. ", "📜 Prompt Sequence Editor", "", Canvas::NodeKind::PromptSequenceEditor},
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
            {"&7. ", "⚡ ComfyUI Workflow", "", Canvas::NodeKind::ComfyWorkflow},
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
        menu.addAction(label, [this, opt, worldPos, fromNodeId, fromPortId]() {
            addNodeAndConnect(opt.kind, worldPos, fromNodeId, fromPortId);
        });
    }

    menu.addSeparator();

    // All Available Nodes submenu
    QMenu *allSub = new GlassMenu("➕ All Available Nodes", &menu);
    menu.addMenu(allSub);
    allSub->setStyleSheet(menu.styleSheet());

    allSub->addAction("⚡ AI Image Editor", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::ImageEditor, worldPos, fromNodeId, fromPortId);
    });
    allSub->addSeparator();

    // Input
    QMenu *inSub = new GlassMenu("📥 Input Nodes", allSub);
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
    QMenu *procSub = new GlassMenu("⚡ Processing & Analysis", allSub);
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
    QMenu *charSub = new GlassMenu("👤 Character Studio", allSub);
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
    QMenu *outSub = new GlassMenu("🎨 Output & Generation", allSub);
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
    QMenu *aiSub = new GlassMenu("🤖 AI & Creative Tools", allSub);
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
        surface->setMinimumWidth(420);
        surface->setProperty("menuBorderColor",accent);
        surface->setProperty("shortcutBadges",true);
        const QRegularExpression symbols("^((?:&[0-9]+\\.\\s*)?)[^\\p{L}\\p{N}&]*");
        auto title=surface->title();title.replace(symbols,"\\1");surface->setTitle(title);
        for(auto* action:surface->actions()){
            if(action->isSeparator())continue;
            auto text=action->text();text.replace(symbols,"\\1");action->setText(text);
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
    };
    glassMenu(&menu);
    for (auto *child : menu.findChildren<QMenu *>())
        glassMenu(child);

    setProperty("connectionMenuActive",true);
    QTimer wireAnchor;
    wireAnchor.setInterval(16);
    const auto anchor=[this,&menu]{
        if(!menu.isVisible()||!m_isConnecting)return;
        const auto start=m_camera.worldToScreen(m_connectingStartWorldPos.x,m_connectingStartWorldPos.y,float(width()),float(height()));
        const auto source=mapToGlobal(QPoint(qRound(start.x),qRound(start.y)));
        const auto rect=menu.geometry();
        QPoint point;
        if(source.x()<rect.left())point={rect.left(),std::clamp(source.y(),rect.top()+12,rect.bottom()-12)};
        else if(source.x()>rect.right())point={rect.right(),std::clamp(source.y(),rect.top()+12,rect.bottom()-12)};
        else point={std::clamp(source.x(),rect.left()+12,rect.right()-12),source.y()<rect.center().y()?rect.top():rect.bottom()};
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
