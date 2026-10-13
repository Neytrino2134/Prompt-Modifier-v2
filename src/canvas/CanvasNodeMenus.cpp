#include "CanvasWidgetSupport.h"
#include "app/GenerationOptionPanel.h"
#include "app/PromptCatalogMenu.h"
#include "services/ModelCatalog.h"

namespace UI {

void CanvasWidget::showModelSelectionMenu(const std::shared_ptr<Canvas::NodeEntity>& node,const QPoint& screenPos) {
    if(!node)return;
    std::vector<GenerationOption> options;
    for(const auto& model:Services::Models::images())options.push_back({model.id,model.label,model.description,(model.provider=="gemini"?"GOOGLE GEMINI  •  ":"OPENAI  •  ")+model.badge});
    GenerationOptionPanel panel("Выбор модели генерации",options,Services::Models::normalize(QString::fromStdString(node->getModel())),false,this);
    applyGlassSurface(&panel,10);panel.place(mapToGlobal(screenPos));
    if(panel.exec()!=QDialog::Accepted)return;
    node->setModel(panel.selection.toStdString());node->setProperty("provider",Services::Models::provider(panel.selection).toStdString());
    if(!Services::Models::resolutions(panel.selection).contains(QString::fromStdString(node->getResolution())))node->setResolution("1K");
    if(!Services::Models::ratios(panel.selection).contains(QString::fromStdString(node->getAspectRatio())))node->setAspectRatio("1:1");
    node->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();emit statusMessageChanged("Selected model: "+Services::Models::label(panel.selection));
}
void CanvasWidget::showAspectRatioMenu(const std::shared_ptr<Canvas::NodeEntity>& node,const QPoint& screenPos) {
    if(!node)return;std::vector<GenerationOption> options;
    for(const auto& ratio:Services::Models::ratios(QString::fromStdString(node->getModel()))) {
        const auto dimensions=ratio.split(':');QString description="Автоматический выбор";
        if(dimensions.size()==2){const int w=dimensions[0].toInt(),h=dimensions[1].toInt();description=w==h?"Квадрат":w>h?"Горизонтальный формат":"Вертикальный формат";}
        options.push_back({ratio,ratio,description,{}});
    }
    GenerationOptionPanel panel("Соотношение сторон",options,QString::fromStdString(node->getAspectRatio()),true,this);applyGlassSurface(&panel,10);panel.place(mapToGlobal(screenPos));
    if(panel.exec()!=QDialog::Accepted)return;node->setAspectRatio(panel.selection.toStdString());node->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();
}
void CanvasWidget::showResolutionMenu(const std::shared_ptr<Canvas::NodeEntity>& node,const QPoint& screenPos) {
    if(!node)return;std::vector<GenerationOption> options;
    for(const auto& resolution:Services::Models::resolutions(QString::fromStdString(node->getModel())))options.push_back({resolution,resolution,resolution=="512px"?"Быстрый черновик":resolution=="1K"?"Стандартная детализация":resolution=="2K"?"Высокая детализация":"Максимальная детализация",{}});
    GenerationOptionPanel panel("Разрешение изображения",options,QString::fromStdString(node->getResolution()),true,this);applyGlassSurface(&panel,10);panel.place(mapToGlobal(screenPos));
    if(panel.exec()!=QDialog::Accepted)return;node->setResolution(panel.selection.toStdString());node->markDirty();m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());update();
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

void CanvasWidget::showPromptCatalogMenu(const std::shared_ptr<Canvas::NodeEntity> &node,
                                         const QPoint &screenPos) {
    if (!node)
        return;
    PromptCatalogMenu menu(Services::PromptLibrary::instance(), this);
    applyGlassSurface(&menu, 10.0f);
    menu.place(mapToGlobal(screenPos));
    if (menu.exec() == QDialog::Accepted) {
        if (menu.openFullManagerRequested) {
            openPromptLibrary(node);
            return;
        }
        if (!menu.selection.isEmpty()) {
            if (m_scene.getEntity(node->getId()) != node)
                return;
            m_textController.finishEditing(m_scene);
            auto current = QString::fromStdString(node->getContentText());
            if (!current.isEmpty())
                current += "\n";
            m_commandHistory.executeCommand(
                std::make_unique<Commands::EditNodeTextCommand>(node, (current + menu.selection).toStdString()));
            m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
            update();
            emit statusMessageChanged("Inserted prompt: " + menu.selection.left(40) + "...");
        }
    }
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
        newNode = Canvas::NodeFactory::createRerouteDotNode(newId, worldPos.x, worldPos.y, fromPort->dataType);
    }

    // Align new node to input socket: horizontally start at worldPos.x, vertically center socket around worldPos.y
    float socketYOffset = 30.0f;
    std::string targetPortId;

    // Priority mappings by node kind and source type
    if (fromPort->dataType == Canvas::PortDataType::Text) {
        if (kind == Canvas::NodeKind::ImageEditor) targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::ImageOutput) targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::PromptProcessor) targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::PromptAnalyzer) targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::PromptSanitizer) targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::Translator) targetPortId = "in_source";
        else if (kind == Canvas::NodeKind::GeminiChat) targetPortId = "in_query";
        else if (kind == Canvas::NodeKind::ImageSequenceGenerator) targetPortId = "in_prompts";
        else if (kind == Canvas::NodeKind::PromptSequenceEditor) targetPortId = "in_sequence";
        else if (kind == Canvas::NodeKind::Note) targetPortId = "in_prompt_data";
        else if (kind == Canvas::NodeKind::ThreeDGenerator) targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::ThreeDViewer) targetPortId = "in_url";
        else if (kind == Canvas::NodeKind::ComfyWorkflow) targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::ScriptViewer) targetPortId = "in_script";
        else if (kind == Canvas::NodeKind::ScriptGenerator) targetPortId = "in_idea";
        else if (kind == Canvas::NodeKind::VideoOutput) targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::VideoPromptProcessor) targetPortId = "in_prompt";
        else if (kind == Canvas::NodeKind::CharacterGenerator) targetPortId = "in_concept";
        else if (kind == Canvas::NodeKind::CharacterCard) targetPortId = "in_style";
        else if (kind == Canvas::NodeKind::DataReader) targetPortId = "in_data";
        else if (kind == Canvas::NodeKind::RerouteDot) targetPortId = "in";
    } else if (fromPort->dataType == Canvas::PortDataType::Image) {
        if (kind == Canvas::NodeKind::ImageEditor) targetPortId = "in_image_a";
        else if (kind == Canvas::NodeKind::ImageViewer) targetPortId = "in_image";
        else if (kind == Canvas::NodeKind::ImageAnalyzer) targetPortId = "in_image";
        else if (kind == Canvas::NodeKind::BatchPrepare) targetPortId = "in_image";
        else if (kind == Canvas::NodeKind::ThreeDGenerator) targetPortId = "in_front";
        else if (kind == Canvas::NodeKind::CharacterCard) targetPortId = "in_avatar";
        else if (kind == Canvas::NodeKind::CharacterAnalyzer) targetPortId = "in_avatar";
        else if (kind == Canvas::NodeKind::ComfyWorkflow) targetPortId = "in_image_a";
        else if (kind == Canvas::NodeKind::ImageSequenceGenerator) targetPortId = "in_images";
        else if (kind == Canvas::NodeKind::GeminiChat) targetPortId = "in_context_image";
        else if (kind == Canvas::NodeKind::MediaViewer) targetPortId = "in_media";
        else if (kind == Canvas::NodeKind::VideoOutput) targetPortId = "in_init_frame";
        else if (kind == Canvas::NodeKind::VideoEditor) targetPortId = "in_clip_a";
        else if (kind == Canvas::NodeKind::DataReader) targetPortId = "in_data";
        else if (kind == Canvas::NodeKind::RerouteDot) targetPortId = "in";
    } else if (fromPort->dataType == Canvas::PortDataType::Model3D) {
        if (kind == Canvas::NodeKind::ThreeDViewer) targetPortId = "in_model";
        else if (kind == Canvas::NodeKind::DataReader) targetPortId = "in_data";
        else if (kind == Canvas::NodeKind::RerouteDot) targetPortId = "in";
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

    // Align new node to input socket: horizontally start at worldPos.x + 20, vertically align target socket to worldPos.y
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
    m_commandHistory.executeCommand(std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(ents)));

    Commands::ChangeConnectionsCommand::Connections addedConns;
    if (!targetPortId.empty() && m_scene.canConnect(fromNodeId, fromPortId, newId, targetPortId)) {
        addedConns.push_back(std::make_shared<Canvas::ConnectionEntity>(
            m_scene.generateConnectionId(), fromNodeId, fromPortId, newId, targetPortId, fromPort->dataType));
    }

    if (!addedConns.empty()) {
        m_commandHistory.executeCommand(std::make_unique<Commands::ChangeConnectionsCommand>(
            &m_scene, Commands::ChangeConnectionsCommand::Connections{}, std::move(addedConns), "Connect New Node"));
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

    // Accent color based on connection data type (matching React original app)
    QString borderColor = "#06b6d4";      // cyan-500 (Text)
    QString glowColor = "rgba(6, 182, 212, 0.35)";
    if (fromType == Canvas::PortDataType::Image) {
        borderColor = "#10b981";          // emerald-500 (Image)
        glowColor = "rgba(16, 185, 129, 0.35)";
    } else if (fromType == Canvas::PortDataType::Model3D) {
        borderColor = "#f59e0b";          // amber-500 (3D)
        glowColor = "rgba(245, 158, 11, 0.35)";
    }

    menu.setStyleSheet(QString(
        "QMenu {"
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
        "}"
    ).arg(borderColor));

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
            {"&2. ", "🖼️ Image Viewer", "W", Canvas::NodeKind::ImageViewer},
            {"&3. ", "🔍 Image Analyzer", "Shift+A", Canvas::NodeKind::ImageAnalyzer},
            {"&4. ", "🗂️ Batch Prepare (3D)", "Shift+D", Canvas::NodeKind::BatchPrepare},
            {"&5. ", "🧊 3D Generation", "Shift+T", Canvas::NodeKind::ThreeDGenerator},
            {"&6. ", "🎞️ Image Sequence Generator", "Shift+Q", Canvas::NodeKind::ImageSequenceGenerator},
            {"&7. ", "⚡ ComfyUI Workflow", "", Canvas::NodeKind::ComfyWorkflow},
            {"&8. ", "👁️ Data Reader", "Shift+R", Canvas::NodeKind::DataReader},
            {"&9. ", "• Reroute Dot", "R", Canvas::NodeKind::RerouteDot},
        };
    } else if (fromType == Canvas::PortDataType::Model3D) {
        quickOptions = {
            {"&1. ", "📦 3D Viewer", "Shift+G", Canvas::NodeKind::ThreeDViewer},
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
    inSub->addAction("🖼️ Image Viewer", [this, worldPos, fromNodeId, fromPortId]() {
        addNodeAndConnect(Canvas::NodeKind::ImageViewer, worldPos, fromNodeId, fromPortId);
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

    const auto glassMenu = [this](QMenu* surface) {
        surface->setAttribute(Qt::WA_TranslucentBackground);
        surface->setStyleSheet(surface->styleSheet() + " QMenu { background: transparent; }");
        applyGlassSurface(surface, 8.0f);
    };
    glassMenu(&menu);
    for (auto* child : menu.findChildren<QMenu*>()) glassMenu(child);

    menu.exec(mapToGlobal(screenPos));

    // If menu was closed without selecting an action, cancel the pending connection wire
    if (m_isConnecting) {
        m_isConnecting = false;
        finishConnectionGesture();
        setCursor(Qt::ArrowCursor);
        update();
    }
}

} // namespace UI

