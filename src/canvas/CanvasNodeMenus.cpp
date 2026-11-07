#include "CanvasWidgetSupport.h"
#include "app/GenerationOptionPanel.h"
#include "app/PromptCatalogMenu.h"
#include "services/ModelCatalog.h"

namespace UI {

void CanvasWidget::refreshAllNodes() {
    for (const auto &[id, ent] : m_scene.getAllEntities()) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node) {
            node->updatePortLayout();
            node->markDirty();
        }
    }
    update();
}

void CanvasWidget::openNodeInspector(std::shared_ptr<Canvas::NodeEntity> node) {
    if (!node)
        return;

    QDialog *dlg = node->getKind() == Canvas::NodeKind::ImageEditor
                       ? static_cast<QDialog *>(new UI::ImageEditorSettingsDialog(
                             node, this,
                             [this, node](const Commands::EditorSettingsState &state) {
                                 if (m_scene.getEntity(node->getId()) != node || node->isGenerating())
                                     return false;
                                 if (Commands::EditorSettingsState::capture(*node) == state)
                                     return true;
                                 m_commandHistory.executeCommand(
                                     std::make_unique<Commands::EditorSettingsCommand>(node, state));
                                 return true;
                             }))
                       : static_cast<QDialog *>(new NodeInspectorDialog(node, this));
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setModal(false);
    connect(dlg, &QDialog::accepted, this, [this, node]() {
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged(QString("Updated node: %1").arg(QString::fromStdString(node->getTitle())));
    });
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void CanvasWidget::spawnNode(Canvas::NodeKind kind, const Canvas::Point2D &worldPos, bool centerOnHeader) {
    Canvas::EntityId id = m_scene.generateId();
    auto node = Canvas::NodeFactory::createNode(kind, id, worldPos.x, worldPos.y);
    if (centerOnHeader)
        node->setPosition(worldPos.x - node->getBounds().width * 0.5f,
                          worldPos.y - node->getHeaderHeight() * 0.5f);
    m_scene.clearSelection();
    node->setSelected(true);

    std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = {node};
    m_commandHistory.executeCommand(
        std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(ents)));
    Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
    emit statusMessageChanged(
        QString("Added %1 node").arg(QString::fromStdString(Canvas::NodeEntity::getNodeKindName(kind))));
}

void CanvasWidget::showContextMenu(const QPoint &screenPos, const Canvas::Point2D &pointerWorld) {
    // Over a docked node the pointer's world point belongs to the node's own camera;
    // anything the menu creates goes to the canvas under the pointer.
    const Canvas::Point2D worldPos = m_hostScopeId
        ? m_hostCanvasCamera.screenToWorld(float(screenPos.x()), float(screenPos.y()), float(width()), float(height()))
        : pointerWorld;
    if (!m_hostScopeId && showArrowMenu(mapToGlobal(screenPos), pointerWorld))
        return;
    GlassMenu menu(this);
    menu.setStyleSheet("QMenu { background-color: #1a1e27; color: #d0d4dc; border: 1px solid #333842; "
                       "font-size: 13px; padding: 4px; }"
                       "QMenu::item { padding: 6px 24px 6px 12px; border-radius: 4px; }"
                       "QMenu::item:selected { background-color: #0078d4; color: #ffffff; }"
                       "QMenu::separator { height: 1px; background: #2f3440; margin: 4px 0px; }");

    auto hitEntity = m_scene.hitTest(pointerWorld.x, pointerWorld.y);
    auto hitNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);

    if (hitNode) {
        menu.addAction(hitNode->isHeaderHidden() ? "Show Panel (H)" : "Hide Panel (H)", [this, hitNode] {
            finishInNodeTextEdit();
            m_commandHistory.executeCommand(std::make_unique<Commands::SetNodeHeaderHiddenCommand>(
                &m_scene, hitNode, !hitNode->isHeaderHidden()));
            update();
        });
        menu.addSeparator();
        float localX = pointerWorld.x - hitNode->getBounds().x;
        float localY = pointerWorld.y - hitNode->getBounds().y;
        auto hitField = Canvas::NodeLayout::hitTestTextField(*hitNode, QPointF(localX, localY));

        if (hitField) {
            // Ensure this text field is active
            if (!m_textController.isFieldActive(hitNode->getId(), hitField->fieldKey)) {
                startInNodeTextEdit(hitNode, hitField->fieldKey, QPointF(localX, localY));
            }

            menu.addAction("✂️ Cut", [this]() { m_textController.cutSelection(m_scene); }, QKeySequence::Cut);

            menu.addAction("📄 Copy", [this]() { m_textController.copySelection(); }, QKeySequence::Copy);

            menu.addAction(
                "📋 Paste", [this]() { m_textController.pasteFromClipboard(m_scene); }, QKeySequence::Paste);

            menu.addAction("Select All", [this]() { m_textController.selectAll(); }, QKeySequence::SelectAll);

            menu.addSeparator();
        }

        if (!hitNode->isSelected()) {
            m_scene.clearSelection();
            hitNode->setSelected(true);
        }

        menu.addAction("✏️ Edit Properties (Double Click)", [this, hitNode]() { openNodeInspector(hitNode); });

        menu.addAction("📋 Duplicate Node", [this, hitNode, worldPos]() {
            spawnNode(hitNode->getKind(), Canvas::Point2D{worldPos.x + 40.0f, worldPos.y + 40.0f}, false);
        });

        menu.addAction("🗑️ Delete Node (Del)", [this]() { deleteSelected(); });

        if (hitNode->getKind() == Canvas::NodeKind::IconConverter) {
            menu.addAction("🖼️ Open Detailed Icon Editor",
                           [this, hitNode]() { openIconConverterModalForNode(hitNode); });
            menu.addAction("💾 Save .ico...", [this, hitNode]() { saveIconForNode(hitNode); });
        }

        if (hitNode->getKind() == Canvas::NodeKind::ComfyWorkflow) {
            menu.addAction("⚡ Open ComfyUI Inspector (Double Click)",
                           [this, hitNode]() { openComfyWorkflowModalForNode(hitNode); });
            menu.addAction("▶️ Run ComfyUI Workflow", [this, hitNode]() { executeChainForNode(hitNode); });
        }

        if (hitNode->getKind() == Canvas::NodeKind::ImageEditor) {
            menu.addAction("▶️ Generate Images (Run Selected)",
                           [this, hitNode]() { generateImageEditorForNode(hitNode); });
            menu.addAction("📝 Send Inputs to Note", [this, hitNode]() { sendEditorInputsToNote(hitNode); });
            menu.addAction("📝 Send Outputs to Note",
                           [this, hitNode]() { sendEditorOutputsToNote(hitNode); });
            menu.addAction("🔄 Sync Prompts with Sequence",
                           [this, hitNode]() { syncEditorPrompts(hitNode); });
            menu.addAction("⇄ Move Selected Input to B",
                           [this, hitNode]() { moveSelectedInputToB(hitNode); });
            menu.addAction("📦 Export Frames as ZIP",
                           [this, hitNode]() { exportEditorImagesZip(hitNode, false); });
            menu.addAction("⚡ Select Provider (Gemini / ComfyUI)",
                           [this, hitNode, screenPos]() { showProviderMenu(hitNode, screenPos); });
        }
        menu.addSeparator();
        addHostingActions(menu, hitNode);
        menu.addSeparator();
    }

    menu.addAction("⚡ Quick Search Node... (Tab / Shift+F)",
                   [this, screenPos, worldPos]() { emit quickSearchRequested(screenPos, worldPos); });

    QMenu *addNodeMenu = new GlassMenu("➕ Add Node Category", &menu);
    menu.addMenu(addNodeMenu);
    addNodeMenu->setStyleSheet(menu.styleSheet());

    addNodeMenu->addAction("⚡ AI Image Editor",
                           [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageEditor, worldPos); });
    addNodeMenu->addSeparator();

    // Input
    QMenu *inSub = new GlassMenu("📥 Input Nodes", addNodeMenu);
    addNodeMenu->addMenu(inSub);
    inSub->setStyleSheet(menu.styleSheet());
    inSub->addAction("📝 Text Input (T)",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::TextInput, worldPos); });
    inSub->addAction("🖼️ Image Viewer (W)",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageViewer, worldPos); });
    inSub->addAction("📥 Image Input (I)",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageInput, worldPos); });
    inSub->addAction("🎬 Media Viewer",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::MediaViewer, worldPos); });
    inSub->addAction("📜 Prompt Sequence Editor",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::PromptSequenceEditor, worldPos); });

    // Processing
    QMenu *procSub = new GlassMenu("⚡ Processing & Analysis", addNodeMenu);
    addNodeMenu->addMenu(procSub);
    procSub->setStyleSheet(menu.styleSheet());
    procSub->addAction("⚙️ Prompt Processor",
                       [this, worldPos]() { spawnNode(Canvas::NodeKind::PromptProcessor, worldPos); });
    procSub->addAction("📽️ Video Prompt Processor",
                       [this, worldPos]() { spawnNode(Canvas::NodeKind::VideoPromptProcessor, worldPos); });
    procSub->addAction("🔍 Image Analyzer",
                       [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageAnalyzer, worldPos); });
    procSub->addAction("📊 Prompt Analyzer",
                       [this, worldPos]() { spawnNode(Canvas::NodeKind::PromptAnalyzer, worldPos); });
    procSub->addAction("🛡️ Prompt Sanitizer",
                       [this, worldPos]() { spawnNode(Canvas::NodeKind::PromptSanitizer, worldPos); });

    // Character
    QMenu *charSub = new GlassMenu("👤 Character Studio", addNodeMenu);
    addNodeMenu->addMenu(charSub);
    charSub->setStyleSheet(menu.styleSheet());
    charSub->addAction("👤 Character Card",
                       [this, worldPos]() { spawnNode(Canvas::NodeKind::CharacterCard, worldPos); });
    charSub->addAction("🧙 Character Generator",
                       [this, worldPos]() { spawnNode(Canvas::NodeKind::CharacterGenerator, worldPos); });
    charSub->addAction("🔎 Character Analyzer",
                       [this, worldPos]() { spawnNode(Canvas::NodeKind::CharacterAnalyzer, worldPos); });
    charSub->addAction("🧍 Pose Creator (OpenPose)",
                       [this, worldPos]() { spawnNode(Canvas::NodeKind::PoseCreator, worldPos); });

    // Output
    QMenu *outSub = new GlassMenu("🎨 Output & Generation", addNodeMenu);
    addNodeMenu->addMenu(outSub);
    outSub->setStyleSheet(menu.styleSheet());
    outSub->addAction("🎨 Image Output",
                      [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageOutput, worldPos); });
    outSub->addAction("🎥 Video Output",
                      [this, worldPos]() { spawnNode(Canvas::NodeKind::VideoOutput, worldPos); });
    outSub->addAction("🎞️ Image Sequence Generator",
                      [this, worldPos]() { spawnNode(Canvas::NodeKind::ImageSequenceGenerator, worldPos); });

    // AI & Advanced Tools
    QMenu *aiSub = new GlassMenu("🤖 AI & Creative Tools", addNodeMenu);
    addNodeMenu->addMenu(aiSub);
    aiSub->setStyleSheet(menu.styleSheet());
    aiSub->addAction("🌐 Translator",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::Translator, worldPos); });
    aiSub->addAction("💬 Gemini Chat",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::GeminiChat, worldPos); });
    aiSub->addAction("📜 Script Generator",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::ScriptGenerator, worldPos); });
    aiSub->addAction("📄 Script Viewer",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::ScriptViewer, worldPos); });
    aiSub->addAction("✂️ Video Editor",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::VideoEditor, worldPos); });
    aiSub->addAction("🧊 3D Generation",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::ThreeDGenerator, worldPos); });
    aiSub->addAction("📦 3D Viewer",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::ThreeDViewer, worldPos); });
    aiSub->addAction("🗂️ Batch Prepare",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::BatchPrepare, worldPos); });
    aiSub->addAction("🖼️ Icon Converter",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::IconConverter, worldPos); });
    aiSub->addAction("👁️ Data Reader",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::DataReader, worldPos); });
    aiSub->addAction("⚡ ComfyUI Workflow",
                     [this, worldPos]() { spawnNode(Canvas::NodeKind::ComfyWorkflow, worldPos); });

    addNodeMenu->addSeparator();
    addNodeMenu->addAction("📌 Note", [this, worldPos]() { spawnNode(Canvas::NodeKind::Note, worldPos); });
    addNodeMenu->addAction("• Reroute Dot",
                           [this, worldPos]() { spawnNode(Canvas::NodeKind::RerouteDot, worldPos); });

    menu.addSeparator();
    menu.addAction("📋 Paste from Clipboard (Ctrl+V)", [this, worldPos]() { pasteFromClipboard(worldPos); });
    menu.addAction("🔍 Frame View (F)", [this]() { frameSelectionOrAll(); });
    menu.addAction("⚡ Spawn 500 Benchmark Items", [this]() { spawnBenchmarkGrid(500); });

    const auto glassMenu = [this](QMenu *surface) {
        surface->setAttribute(Qt::WA_TranslucentBackground);
        surface->setStyleSheet(surface->styleSheet() + " QMenu { background: transparent; }");
        applyGlassSurface(surface, 6.0f);
    };
    glassMenu(&menu);
    for (auto *child : menu.findChildren<QMenu *>())
        glassMenu(child);
    menu.exec(mapToGlobal(screenPos));
}

} // namespace UI
