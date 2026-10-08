#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::showModelSelectionMenu(const std::shared_ptr<Canvas::NodeEntity> &node,
                                          const QPoint &screenPos) {
    if (!node)
        return;
    GlassMenu menu(this);
    menu.setStyleSheet("QMenu {"
                       "  background-color: #0f172a;"
                       "  color: #f8fafc;"
                       "  border: 1px solid #334155;"
                       "  border-radius: 6px;"
                       "  padding: 4px;"
                       "  font-size: 13px;"
                       "}"
                       "QMenu::item {"
                       "  padding: 6px 20px 6px 12px;"
                       "  border-radius: 4px;"
                       "  margin: 1px 2px;"
                       "}"
                       "QMenu::item:selected {"
                       "  background-color: #0284c7;"
                       "  color: #ffffff;"
                       "}");

    std::string curModel = node->getModel();
    if (curModel.empty())
        curModel = "gemini-2.5-flash-image";

    for (const auto &m : s_allImageModels) {
        QAction *act = menu.addAction(m.label);
        act->setCheckable(true);
        if (m.id.toStdString() == curModel) {
            act->setChecked(true);
        }
        QString mid = m.id;
        QString mlabel = m.label;
        connect(act, &QAction::triggered, this, [this, node, mid, mlabel]() {
            node->setModel(mid.toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Selected model: " + mlabel);
        });
    }

    const auto glassMenu = [this](QMenu* surface) {
        surface->setAttribute(Qt::WA_TranslucentBackground);
        surface->setStyleSheet(surface->styleSheet() + " QMenu { background: transparent; }");
        applyGlassSurface(surface, 6.0f);
    };
    glassMenu(&menu);
    for (auto* child : menu.findChildren<QMenu*>()) glassMenu(child);
    menu.exec(mapToGlobal(screenPos));
}

void CanvasWidget::showAspectRatioMenu(const std::shared_ptr<Canvas::NodeEntity> &node,
                                       const QPoint &screenPos) {
    if (!node)
        return;
    GlassMenu menu(this);
    menu.setStyleSheet("QMenu {"
                       "  background-color: #0f172a;"
                       "  color: #f8fafc;"
                       "  border: 1px solid #334155;"
                       "  border-radius: 6px;"
                       "  padding: 4px;"
                       "  font-size: 13px;"
                       "}"
                       "QMenu::item {"
                       "  padding: 6px 20px 6px 12px;"
                       "  border-radius: 4px;"
                       "  margin: 1px 2px;"
                       "}"
                       "QMenu::item:selected {"
                       "  background-color: #0284c7;"
                       "  color: #ffffff;"
                       "}");

    QStringList ratios = {"1:1", "16:9", "9:16", "4:3", "3:4"};
    std::string curRatio = node->getAspectRatio();
    if (curRatio.empty())
        curRatio = "1:1";

    for (const auto &r : ratios) {
        QAction *act = menu.addAction(r);
        act->setCheckable(true);
        if (r.toStdString() == curRatio) {
            act->setChecked(true);
        }
        connect(act, &QAction::triggered, this, [this, node, r]() {
            node->setAspectRatio(r.toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Selected Aspect Ratio: " + r);
        });
    }

    const auto glassMenu = [this](QMenu* surface) {
        surface->setAttribute(Qt::WA_TranslucentBackground);
        surface->setStyleSheet(surface->styleSheet() + " QMenu { background: transparent; }");
        applyGlassSurface(surface, 6.0f);
    };
    glassMenu(&menu);
    for (auto* child : menu.findChildren<QMenu*>()) glassMenu(child);
    menu.exec(mapToGlobal(screenPos));
}

void CanvasWidget::showQualityMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &screenPos) {
    if (!node)
        return;
    GlassMenu menu(this);
    menu.setStyleSheet("QMenu {"
                       "  background-color: #0f172a;"
                       "  color: #f8fafc;"
                       "  border: 1px solid #334155;"
                       "  border-radius: 6px;"
                       "  padding: 4px;"
                       "  font-size: 13px;"
                       "}"
                       "QMenu::item {"
                       "  padding: 6px 20px 6px 12px;"
                       "  border-radius: 4px;"
                       "  margin: 1px 2px;"
                       "}"
                       "QMenu::item:selected {"
                       "  background-color: #0284c7;"
                       "  color: #ffffff;"
                       "}");

    QStringList qualities = {"Low", "Standard", "High", "Ultra"};
    std::string curQ = node->getQuality();
    if (curQ.empty())
        curQ = "high";

    for (const auto &q : qualities) {
        QAction *act = menu.addAction(q);
        act->setCheckable(true);
        if (q.toLower().toStdString() == curQ) {
            act->setChecked(true);
        }
        connect(act, &QAction::triggered, this, [this, node, q]() {
            node->setQuality(q.toLower().toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Selected Quality: " + q);
        });
    }

    menu.addSeparator();
    QMenu *fmtSub = new GlassMenu("Output Format", &menu);
    menu.addMenu(fmtSub);
    fmtSub->setStyleSheet(menu.styleSheet());
    QStringList fmts = {"PNG", "JPEG", "WebP"};
    std::string curF = node->getOutputFormat();
    if (curF.empty())
        curF = "png";
    for (const auto &f : fmts) {
        QAction *fact = fmtSub->addAction(f);
        fact->setCheckable(true);
        if (f.toLower().toStdString() == curF)
            fact->setChecked(true);
        connect(fact, &QAction::triggered, this, [this, node, f]() {
            node->setOutputFormat(f.toLower().toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Selected Output Format: " + f);
        });
    }

    const auto glassMenu = [this](QMenu* surface) {
        surface->setAttribute(Qt::WA_TranslucentBackground);
        surface->setStyleSheet(surface->styleSheet() + " QMenu { background: transparent; }");
        applyGlassSurface(surface, 6.0f);
    };
    glassMenu(&menu);
    for (auto* child : menu.findChildren<QMenu*>()) glassMenu(child);
    menu.exec(mapToGlobal(screenPos));
}

void CanvasWidget::showFormatMenu(const std::shared_ptr<Canvas::NodeEntity> &node, const QPoint &screenPos) {
    if (!node)
        return;
    GlassMenu menu(this);
    menu.setStyleSheet("QMenu { background-color: #0f172a; color: #f8fafc; border: 1px solid #334155; "
                       "border-radius: 6px; padding: 4px; font-size: 13px; }"
                       "QMenu::item { padding: 6px 20px 6px 12px; border-radius: 4px; margin: 1px 2px; }"
                       "QMenu::item:selected { background-color: #0284c7; color: #ffffff; }");
    QStringList fmts = {"PNG", "JPEG", "WebP"};
    std::string curF = node->getOutputFormat();
    if (curF.empty())
        curF = "png";
    for (const auto &f : fmts) {
        QAction *fact = menu.addAction(f);
        fact->setCheckable(true);
        if (f.toLower().toStdString() == curF)
            fact->setChecked(true);
        connect(fact, &QAction::triggered, this, [this, node, f]() {
            node->setOutputFormat(f.toLower().toStdString());
            node->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Selected Output Format: " + f);
        });
    }
    const auto glassMenu = [this](QMenu* surface) {
        surface->setAttribute(Qt::WA_TranslucentBackground);
        surface->setStyleSheet(surface->styleSheet() + " QMenu { background: transparent; }");
        applyGlassSurface(surface, 6.0f);
    };
    glassMenu(&menu);
    for (auto* child : menu.findChildren<QMenu*>()) glassMenu(child);
    menu.exec(mapToGlobal(screenPos));
}

void CanvasWidget::refreshAllNodes() {
    for (const auto &[id, ent] : m_scene.getAllEntities()) {
        auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
        if (node) {
            node->markDirty();
        }
    }
    update();
}

void CanvasWidget::openPromptLibrary(std::shared_ptr<Canvas::NodeEntity> node) {
    UI::PromptLibraryDialog dialog(
        QString::fromStdString(node->getContentText()),
        [this, node](QString text) {
            if (m_scene.getEntity(node->getId()) != node)
                return;
            auto current = QString::fromStdString(node->getContentText()).trimmed();
            if (!current.isEmpty())
                text = current + ", " + text;
            m_commandHistory.executeCommand(
                std::make_unique<Commands::EditNodeTextCommand>(node, text.toStdString()));
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
        },
        this);
    dialog.exec();
}

void CanvasWidget::showLibraryDropdownMenu(const std::shared_ptr<Canvas::NodeEntity> &node,
                                           const QPoint &screenPos) {
    if (!node)
        return;

    GlassMenu menu(this);
    menu.setStyleSheet("QMenu { background-color: #1a1e27; color: #d0d4dc; border: 1px solid #333842; "
                       "font-size: 12px; padding: 4px; }"
                       "QMenu::item { padding: 6px 20px 6px 10px; border-radius: 4px; }"
                       "QMenu::item:selected { background-color: #0891b2; color: #ffffff; }"
                       "QMenu::separator { height: 1px; background: #2f3440; margin: 4px 0px; }");

    auto &lib = Services::PromptLibrary::instance();
    auto allItems = lib.items();

    auto insertTextIntoNode = [this, node](const QString &snippet) {
        if (m_scene.getEntity(node->getId()) != node)
            return;
        if (m_textController.isFieldActive(node->getId(), "content")) {
            m_textController.pasteFromClipboard(m_scene); // or direct insertion
        }
        auto cur = QString::fromStdString(node->getContentText()).trimmed();
        QString nextText = cur.isEmpty() ? snippet : cur + ", " + snippet;
        m_commandHistory.executeCommand(
            std::make_unique<Commands::EditNodeTextCommand>(node, nextText.toStdString()));
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("Inserted prompt: " + snippet.left(30) + "...");
    };

    // Recursive helper to populate folder submenus
    std::function<void(QMenu *, const QString &)> buildMenuLevel = [&](QMenu *parentMenu,
                                                                       const QString &parentId) {
        auto childItems = lib.children(parentId);
        // Sort folders first, then items
        std::sort(childItems.begin(), childItems.end(),
                  [](const Services::PromptLibraryItem &a, const Services::PromptLibraryItem &b) {
                      if (a.folder != b.folder)
                          return a.folder > b.folder;
                      return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
                  });

        for (const auto &item : childItems) {
            if (item.folder) {
                QMenu *sub = new GlassMenu("📁 " + item.name, parentMenu);
    parentMenu->addMenu(sub);
                sub->setStyleSheet(parentMenu->styleSheet());
                buildMenuLevel(sub, item.id);
            } else {
                QString snippet = item.content.isEmpty() ? item.name : item.content;
                parentMenu->addAction("📝 " + item.name,
                                      [insertTextIntoNode, snippet]() { insertTextIntoNode(snippet); });
            }
        }
    };

    buildMenuLevel(&menu, QString());

    if (allItems.isEmpty()) {
        auto *act = menu.addAction("(Library is empty)");
        act->setEnabled(false);
    }

    menu.addSeparator();
    menu.addAction("📚 Open Full Library Manager...", [this, node]() { openPromptLibrary(node); });

    const auto glassMenu = [this](QMenu* surface) {
        surface->setAttribute(Qt::WA_TranslucentBackground);
        surface->setStyleSheet(surface->styleSheet() + " QMenu { background: transparent; }");
        applyGlassSurface(surface, 6.0f);
    };
    glassMenu(&menu);
    for (auto* child : menu.findChildren<QMenu*>()) glassMenu(child);
    menu.exec(mapToGlobal(screenPos));
}

void CanvasWidget::showProviderMenu(const std::shared_ptr<Canvas::NodeEntity> &node,
                                    const QPoint &screenPos) {
    if (!node)
        return;
    GlassMenu menu(this);
    menu.setStyleSheet("QMenu { background-color: #1a1e27; color: #d0d4dc; border: 1px solid #333842; "
                       "font-size: 13px; padding: 4px; }"
                       "QMenu::item { padding: 6px 24px 6px 12px; border-radius: 4px; }"
                       "QMenu::item:selected { background-color: #0078d4; color: #ffffff; }");

    std::string curProvider = node->getProperty("provider", "gemini");
    menu.addAction(curProvider == "gemini" ? "✓ ✨ Gemini Cloud API" : "✨ Gemini Cloud API", [this, node]() {
        node->setProperty("provider", "gemini");
        node->markDirty();
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        emit statusMessageChanged("Switched Image Editor provider to Gemini Cloud API");
    });

    menu.addAction(curProvider == "comfy-local" ? "✓ ⚡ ComfyUI (Local / Remote)"
                                                : "⚡ ComfyUI (Local / Remote)",
                   [this, node]() {
                       node->setProperty("provider", "comfy-local");
                       node->markDirty();
                       m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                       update();
                       emit statusMessageChanged("Switched Image Editor provider to ComfyUI");
                   });
    menu.addSeparator();
    menu.addAction("Configure Comfy workflow and bindings...",
                   [this, node]() { openComfyWorkflowModalForNode(node); });

    const auto glassMenu = [this](QMenu* surface) {
        surface->setAttribute(Qt::WA_TranslucentBackground);
        surface->setStyleSheet(surface->styleSheet() + " QMenu { background: transparent; }");
        applyGlassSurface(surface, 6.0f);
    };
    glassMenu(&menu);
    for (auto* child : menu.findChildren<QMenu*>()) glassMenu(child);
    menu.exec(mapToGlobal(screenPos));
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

void CanvasWidget::spawnNode(Canvas::NodeKind kind, const Canvas::Point2D &worldPos) {
    Canvas::EntityId id = m_scene.generateId();
    auto node = Canvas::NodeFactory::createNode(kind, id, worldPos.x, worldPos.y);
    m_scene.clearSelection();
    node->setSelected(true);

    std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = {node};
    m_commandHistory.executeCommand(
        std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(ents)));
    Services::AudioService::instance().playSound(Services::SoundEffect::NodeSpawn);
    emit statusMessageChanged(
        QString("Added %1 node").arg(QString::fromStdString(Canvas::NodeEntity::getNodeKindName(kind))));
}

void CanvasWidget::showContextMenu(const QPoint &screenPos, const Canvas::Point2D &worldPos) {
    GlassMenu menu(this);
    menu.setStyleSheet("QMenu { background-color: #1a1e27; color: #d0d4dc; border: 1px solid #333842; "
                       "font-size: 13px; padding: 4px; }"
                       "QMenu::item { padding: 6px 24px 6px 12px; border-radius: 4px; }"
                       "QMenu::item:selected { background-color: #0078d4; color: #ffffff; }"
                       "QMenu::separator { height: 1px; background: #2f3440; margin: 4px 0px; }");

    auto hitEntity = m_scene.hitTest(worldPos.x, worldPos.y);
    auto hitNode = std::dynamic_pointer_cast<Canvas::NodeEntity>(hitEntity);

    if (hitNode) {
        menu.addAction(hitNode->isHeaderHidden()?"Show Panel (H)":"Hide Panel (H)",[this,hitNode]{
            finishInNodeTextEdit();
            m_commandHistory.executeCommand(std::make_unique<Commands::SetNodeHeaderHiddenCommand>(&m_scene,hitNode,!hitNode->isHeaderHidden()));
            update();
        });
        menu.addSeparator();
        float localX = worldPos.x - hitNode->getBounds().x;
        float localY = worldPos.y - hitNode->getBounds().y;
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
            spawnNode(hitNode->getKind(), Canvas::Point2D{worldPos.x + 40.0f, worldPos.y + 40.0f});
        });

        menu.addAction("🗑️ Delete Node (Del)", [this]() { deleteSelected(); });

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
    }

    menu.addAction("⚡ Quick Search Node... (Tab / Shift+A)",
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

    const auto glassMenu = [this](QMenu* surface) {
        surface->setAttribute(Qt::WA_TranslucentBackground);
        surface->setStyleSheet(surface->styleSheet() + " QMenu { background: transparent; }");
        applyGlassSurface(surface, 6.0f);
    };
    glassMenu(&menu);
    for (auto* child : menu.findChildren<QMenu*>()) glassMenu(child);
    menu.exec(mapToGlobal(screenPos));
}

} // namespace UI
