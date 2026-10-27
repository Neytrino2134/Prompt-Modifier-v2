#include "MainWindow.h"
#include "ShortcutRegistry.h"
#include "MainWindowUiTypes.h"
#include "ImageEditorSettingsDialog.h"
#include "../rendering/NodeUiRenderer.h"
#include "../canvas/EditorCanvasPaging.h"
#include "Application.h"
#include "ApiKeyDialog.h"
#include "SettingsDialog.h"
#include "HistoryModal.h"
#include "CatalogModal.h"
#include "TaskQueueModal.h"
#include "StatisticsModal.h"
#include "WelcomeScreenDialog.h"
#include "ImageViewerModal.h"
#include "HelpModal.h"
#include "../commands/EntityCommands.h"
#include "../services/GraphExecutionEngine.h"
#include "../services/ImageRecipeRestore.h"
#include "../services/BatchImageService.h"
#include "../serialization/SceneSerializer.h"
#include "../canvas/NodeFactory.h"

#include <QMenuBar>
#include <QHash>
#include <QRegularExpression>
#include "VectorIcons.h"
#include <QMenu>
#include <QStatusBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QApplication>
#include <QStyleFactory>
#include <QStandardPaths>
#include <QDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>
#include <QKeyEvent>
#include <QGraphicsDropShadowEffect>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

namespace App {

void MainWindow::createMenus() {
    QMenuBar *mb = m_customMenuBar ? m_customMenuBar : menuBar();

    // File Menu
    QMenu *fileMenu = mb->addMenu("&File");
    fileMenu->addAction("&Import Images...", this, &MainWindow::onImportImages, QKeySequence("Ctrl+I"));
    fileMenu->addAction("&Export Canvas Image...", this, &MainWindow::onExportCanvasImage,
                        QKeySequence("Ctrl+E"));
    fileMenu->addSeparator();
    fileMenu->addAction("&Open Project...", this, &MainWindow::onOpenProject, QKeySequence::Open);
    fileMenu->addAction("&Save Project...", this, &MainWindow::onSaveProject, QKeySequence::Save);
    fileMenu->addSeparator();
    fileMenu->addAction("&Clear Canvas", this, &MainWindow::onClearCanvas);
    fileMenu->addSeparator();
    fileMenu->addAction("E&xit", this, &QWidget::close, QKeySequence::Quit);

    // Edit Menu
    QMenu *editMenu = mb->addMenu("&Edit");
    editMenu->addAction(
        "&Undo", [this]() { m_canvasWidget->getCommandHistory().undo(); }, QKeySequence::Undo);
    editMenu->addAction(
        "&Redo", [this]() { m_canvasWidget->getCommandHistory().redo(); }, QKeySequence::Redo);
    editMenu->addSeparator();
    editMenu->addAction(
        "&Copy Selection",
        [this]() {
            if (m_canvasWidget->getTextController().isActive()) {
                m_canvasWidget->getTextController().copySelection();
            } else {
                m_canvasWidget->copySelectionToClipboard();
            }
        },
        QKeySequence::Copy);
    editMenu->addAction(
        "&Duplicate Selection", [this]() { m_canvasWidget->duplicateSelected(); }, QKeySequence("Ctrl+D"));
    editMenu->addAction(
        "&Paste",
        [this]() {
            if (m_canvasWidget->getTextController().isActive()) {
                m_canvasWidget->getTextController().pasteFromClipboard(m_canvasWidget->getScene());
            } else {
                m_canvasWidget->pasteFromClipboard();
            }
        },
        QKeySequence::Paste);
    editMenu->addAction(
        "&Select All",
        [this]() {
            if (m_canvasWidget->getTextController().isActive()) {
                m_canvasWidget->getTextController().selectAll();
            } else {
                m_canvasWidget->getScene().selectAll();
            }
        },
        QKeySequence::SelectAll);
    editMenu->addAction(
        "&Delete Selected", [this]() { m_canvasWidget->deleteSelected(); }, QKeySequence::Delete);
    editMenu->addSeparator();

    // Align Nodes Submenu
    QMenu *alignMenu = editMenu->addMenu("📐 &Align Selected Nodes");
    alignMenu->setStyleSheet(mb->styleSheet());
    alignMenu->addAction("Align &Left", [this]() {
        m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::Left);
    });
    alignMenu->addAction("Align &Center Horizontal", [this]() {
        m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::CenterHorizontal);
    });
    alignMenu->addAction("Align &Right", [this]() {
        m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::Right);
    });
    alignMenu->addSeparator();
    alignMenu->addAction(
        "Align &Top", [this]() { m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::Top); });
    alignMenu->addAction("Align &Center Vertical", [this]() {
        m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::CenterVertical);
    });
    alignMenu->addAction("Align &Bottom", [this]() {
        m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::Bottom);
    });
    alignMenu->addSeparator();
    alignMenu->addAction("Distribute &Horizontally", [this]() {
        m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::DistributeHorizontally);
    });
    alignMenu->addAction("Distribute &Vertically", [this]() {
        m_canvasWidget->alignSelectedNodes(UI::CanvasWidget::NodeAlignMode::DistributeVertically);
    });

    // Nodes Menu
    QMenu *nodesMenu = mb->addMenu("&Nodes");
    nodesMenu->addAction("⚡ &AI Image Editor", [this]() {
        m_canvasWidget->spawnNode(Canvas::NodeKind::ImageEditor, Canvas::Point2D{0, 0});
    });
    nodesMenu->addSeparator();
    nodesMenu->addAction("📝 &Text Input", [this]() {
        m_canvasWidget->spawnNode(Canvas::NodeKind::TextInput, Canvas::Point2D{0, 0});
    });
    nodesMenu->addAction("🖼️ &Image Viewer", [this]() {
        m_canvasWidget->spawnNode(Canvas::NodeKind::ImageViewer, Canvas::Point2D{0, 0});
    });
    nodesMenu->addAction("📥 Image &Input", [this]() {
        m_canvasWidget->spawnNode(Canvas::NodeKind::ImageInput, Canvas::Point2D{0, 0});
    });
    nodesMenu->addAction("⚙️ &Prompt Processor", [this]() {
        m_canvasWidget->spawnNode(Canvas::NodeKind::PromptProcessor, Canvas::Point2D{0, 0});
    });
    nodesMenu->addAction("🎨 Image &Output", [this]() {
        m_canvasWidget->spawnNode(Canvas::NodeKind::ImageOutput, Canvas::Point2D{0, 0});
    });
    nodesMenu->addSeparator();
    nodesMenu->addAction("👤 &Character Card", [this]() {
        m_canvasWidget->spawnNode(Canvas::NodeKind::CharacterCard, Canvas::Point2D{0, 0});
    });
    nodesMenu->addAction("🔍 Image &Analyzer", [this]() {
        m_canvasWidget->spawnNode(Canvas::NodeKind::ImageAnalyzer, Canvas::Point2D{0, 0});
    });
    nodesMenu->addAction("🌐 &Translator", [this]() {
        m_canvasWidget->spawnNode(Canvas::NodeKind::Translator, Canvas::Point2D{0, 0});
    });
    nodesMenu->addAction("💬 &Gemini Chat", [this]() {
        m_canvasWidget->spawnNode(Canvas::NodeKind::GeminiChat, Canvas::Point2D{0, 0});
    });
    nodesMenu->addSeparator();
    nodesMenu->addAction(
        "📌 &Note", [this]() { m_canvasWidget->spawnNode(Canvas::NodeKind::Note, Canvas::Point2D{0, 0}); });
    nodesMenu->addAction("• &Reroute Dot", [this]() {
        m_canvasWidget->spawnNode(Canvas::NodeKind::RerouteDot, Canvas::Point2D{0, 0});
    });

    // View Menu
    QMenu *viewMenu = mb->addMenu("&View");
    auto *glassTestAction = viewMenu->addAction(QString::fromUtf8("Тестовая стеклянная панель"));
    glassTestAction->setCheckable(true);
    glassTestAction->setChecked(m_canvasWidget->isGlassTestPanelVisible());
    connect(glassTestAction, &QAction::toggled, m_canvasWidget, &UI::CanvasWidget::setGlassTestPanelVisible);
    viewMenu->addAction("⛶ Toggle &Full Screen", this, &MainWindow::toggleFullScreenMode,
                        QKeySequence("Ctrl+F"));
    viewMenu->addAction("&Frame Selection / All", this, &MainWindow::onFrameAll, QKeySequence(Qt::Key_F));
    viewMenu->addAction("&Reset Zoom (100%)", this, &MainWindow::onResetZoom, QKeySequence("Ctrl+0"));
    viewMenu->addAction("Zoom &In", this, &MainWindow::onZoomIn, QKeySequence::ZoomIn);
    viewMenu->addAction("Zoom &Out", this, &MainWindow::onZoomOut, QKeySequence::ZoomOut);
    viewMenu->addSeparator();
    viewMenu->addAction(
        "📊 &Graph Statistics & Telemetry...",
        [this]() {
            auto *dlg = new UI::StatisticsModal(m_canvasWidget->getScene(), m_canvasWidget->getCamera(),
                                                m_canvasWidget->getCurrentFps(),
                                                m_canvasWidget->getCurrentFrameTimeMs(), this);
            dlg->setAttribute(Qt::WA_DeleteOnClose);
            dlg->setModal(false);
            dlg->show();
            dlg->raise();
            dlg->activateWindow();
        },
        QKeySequence(Qt::Key_F2));
    auto* taskPanelAction=viewMenu->addAction(
        "⏳ &Task Queue...", [this]() { toggleGenerationPanel(false); }, QKeySequence("Ctrl+T"));
    auto* historyPanelAction=viewMenu->addAction(
        "🕒 &Generation History...", [this]() { toggleGenerationPanel(true); }, QKeySequence("Ctrl+H"));
    UI::ShortcutRegistry::instance().bind(taskPanelAction,"app.task_panel","Общие");
    UI::ShortcutRegistry::instance().bind(historyPanelAction,"app.history_panel","Общие");
    viewMenu->addAction(
        "💡 &Preset & Prompt Catalog...",
        [this]() {
            auto *dlg = new UI::CatalogModal(this);
            dlg->setAttribute(Qt::WA_DeleteOnClose);
            dlg->setModal(false);
            connect(dlg, &UI::CatalogModal::spawnPresetRequested, this,
                    [this](const UI::CatalogEntry &entry) {
                        float w = static_cast<float>(m_canvasWidget->width());
                        float h = static_cast<float>(m_canvasWidget->height());
                        Canvas::Point2D centerWorld =
                            m_canvasWidget->getCamera().screenToWorld(w * 0.5f, h * 0.5f, w, h);
                        auto node = Canvas::NodeFactory::createNode(
                            entry.defaultKind, m_canvasWidget->getScene().generateId(), centerWorld.x,
                            centerWorld.y, entry.title.toStdString());
                        if (node) {
                            if (!entry.promptSnippet.isEmpty())
                                node->setContentText(entry.promptSnippet.toStdString());
                            m_canvasWidget->getScene().clearSelection();
                            node->setSelected(true);
                            std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = {node};
                            m_canvasWidget->getCommandHistory().executeCommand(
                                std::make_unique<Commands::AddEntitiesCommand>(&m_canvasWidget->getScene(),
                                                                               std::move(ents)));
                            m_appHeader->showToast(QString("Spawned %1").arg(entry.title), "success");
                        }
                    });
            dlg->show();
            dlg->raise();
            dlg->activateWindow();
        },
        QKeySequence("Ctrl+K"));
    viewMenu->addSeparator();
    viewMenu->addAction(
        "🖥️ &Debug Console Log...",
        [this]() {
            if (m_debugConsolePanel) {
                m_debugConsolePanel->toggleVisible();
                repositionOverlayPanels();
            }
        },
        QKeySequence(Qt::Key_F12));
    viewMenu->addAction(
        "Toggle &Performance HUD (F3)", [this]() { m_canvasWidget->toggleDebugOverlay(); },
        QKeySequence(Qt::Key_F3));

    // Benchmark Menu
    QMenu *benchmarkMenu = mb->addMenu("&Benchmark");
    benchmarkMenu->addAction("Spawn &100 Entities", [this]() { onSpawnBenchmark(100); });
    benchmarkMenu->addAction("Spawn &500 Entities", [this]() { onSpawnBenchmark(500); });
    benchmarkMenu->addAction("Spawn &1,000 Entities", [this]() { onSpawnBenchmark(1000); });
    benchmarkMenu->addAction("Spawn &5,000 Entities", [this]() { onSpawnBenchmark(5000); });

    // Settings Menu
    QMenu *settingsMenu = mb->addMenu("&Settings");
    settingsMenu->addAction("🔑 &API Keys & AI Config...", this, &MainWindow::onOpenApiKeySettings);

    // Help Menu
    QMenu *helpMenu = mb->addMenu("&Help");
    helpMenu->addAction("&Controls & Shortcuts...", this, &MainWindow::onShowHelp,
                        QKeySequence::HelpContents);
    helpMenu->addAction("&About PromptModifier2", [this]() {
        QMessageBox::about(this, "About PromptModifier2 Canvas",
                           "<h3>PromptModifier2 - GPU Infinite Canvas (v0.1.0)</h3>"
                           "<p>Milestone 1 Architecture Prototype</p>"
                           "<p>Native C++20 + Qt 6 + Direct3D 11 GPU-accelerated infinite reference canvas "
                           "with Google Gemini & Imagen 3 AI integration.</p>");
    });

    // Flat monochrome icons for every item; emoji prefixes in the labels are dropped.
    using UI::IconType;
    static const QHash<QString, IconType> icons{
        {"Import Images...", IconType::Image}, {"Export Canvas Image...", IconType::ArchiveBox},
        {"Open Project...", IconType::Folder}, {"Save Project...", IconType::Save},
        {"Clear Canvas", IconType::ClearCacheBroom}, {"Exit", IconType::WinClose},
        {"Undo", IconType::Undo}, {"Redo", IconType::Redo}, {"Copy Selection", IconType::Copy},
        {"Duplicate Selection", IconType::Stack}, {"Paste", IconType::ClipboardPaste},
        {"Select All", IconType::SelectMarquee}, {"Delete Selected", IconType::TrashCan},
        {"Align Selected Nodes", IconType::GridDots},
        {"AI Image Editor", IconType::Camera}, {"Text Input", IconType::LetterT},
        {"Image Viewer", IconType::Eye}, {"Image Input", IconType::Image},
        {"Prompt Processor", IconType::Stack}, {"Image Output", IconType::Image},
        {"Character Card", IconType::LetterA}, {"Image Analyzer", IconType::CropPen},
        {"Translator", IconType::MoreDots}, {"Gemini Chat", IconType::LetterA},
        {"Note", IconType::PromptDoc}, {"Reroute Dot", IconType::RerouteFast},
        {"Тестовая стеклянная панель", IconType::PanelAnimationBg},
        {"Toggle Full Screen", IconType::FullscreenBox}, {"Frame Selection / All", IconType::Crosshair},
        {"Reset Zoom (100%)", IconType::ResetCanvasLoop}, {"Zoom In", IconType::Plus}, {"Zoom Out", IconType::Minus},
        {"Graph Statistics & Telemetry...", IconType::StatusToggleBars}, {"Task Queue...", IconType::QueueDrawerDoc},
        {"Generation History...", IconType::HistoryClock}, {"Preset & Prompt Catalog...", IconType::SparkleLogo},
        {"Debug Console Log...", IconType::TerminalConsole}, {"Toggle Performance HUD (F3)", IconType::GenerationBolt},
        {"API Keys & AI Config...", IconType::SettingsGear}, {"Controls & Shortcuts...", IconType::HelpQuestion},
        {"About PromptModifier2", IconType::SparkleLogo}};
    const auto decorate = [](auto &&self, QMenu *menu) -> void {
        for (auto *action : menu->actions()) {
            if (action->isSeparator())
                continue;
            auto text = action->text();
            text.remove(QRegularExpression("^[^\\p{L}&]+"));
            action->setText(text);
            QString key = text;
            key.remove('&');
            IconType type = IconType::Lines;
            if (icons.contains(key))
                type = icons.value(key);
            else if (key.startsWith("Distribute"))
                type = IconType::GridDots;
            else if (key.startsWith("Spawn"))
                type = IconType::GenerationBolt;
            action->setIcon(UI::VectorIcons::get(type, 16, "#8fb8d9", "#ffffff", "#ffffff"));
            if (action->menu())
                self(self, action->menu());
        }
    };
    for (auto *topAction : mb->actions())
        if (topAction->menu())
            decorate(decorate, topAction->menu());
}

} // namespace App
