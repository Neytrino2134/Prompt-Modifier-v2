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
#include "MeshFlowLauncher.h"
#include "AppHeader.h"
#include <QFileInfo>
#include <QProcess>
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
    fileMenu->addAction("&Save Project As...", this, &MainWindow::onSaveProject, QKeySequence::SaveAs);
    fileMenu->addAction("Save Canvas As...", this, &MainWindow::onSaveCanvas, QKeySequence("Ctrl+Alt+Shift+S"));
    fileMenu->addAction("Quick Save", this, &MainWindow::onQuickSave, QKeySequence::Save);
    fileMenu->addSeparator();
    fileMenu->addAction("&Clear Canvas", this, &MainWindow::onClearCanvas);
    auto* closeTabAction=fileMenu->addAction("Close &Tab", this, [this]{ onTabClosed(m_activeTabId); }, QKeySequence("Ctrl+W"));
    UI::ShortcutRegistry::instance().bind(closeTabAction,"app.close_tab","Общие");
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

    // Nodes Menu: same groups, order and key hints as the bottom node dock.
    QMenu *nodesMenu = mb->addMenu("&Nodes");
    struct NodeEntry { const char *title; const char *keys; Canvas::NodeKind kind; };
    struct NodeGroup { const char *title; std::vector<NodeEntry> nodes; };
    using K = Canvas::NodeKind;
    const std::vector<NodeGroup> nodeGroups{
        {"General", {{"Note", "N", K::Note}, {"Data Reader", "Shift+R", K::DataReader}}},
        {"Input", {{"Text Input", "T", K::TextInput}, {"Image Viewer", "Shift+V", K::ImageViewer},
                   {"Image Input", "I", K::ImageInput}, {"Media Viewer", "M", K::MediaViewer},
                   {"Prompt Sequence", "Shift+Q", K::PromptSequenceEditor}}},
        {"Processing", {{"Image Editor", "Shift+I", K::ImageEditor}, {"Image Analyzer", "", K::ImageAnalyzer}, {"Icon Converter", "Shift+C", K::IconConverter},
                        {"Prompt Processor", "P", K::PromptProcessor}, {"Prompt Analyzer", "A", K::PromptAnalyzer},
                        {"Prompt Sanitizer", "Ctrl+Alt+S", K::PromptSanitizer}, {"Translator", "L", K::Translator}}},
        {"Character", {{"Character Card", "Ctrl+Shift+C", K::CharacterCard},
                       {"Character Analyzer", "Ctrl+Shift+A", K::CharacterAnalyzer},
                       {"Character Generator", "", K::CharacterGenerator}, {"Pose Creator", "Shift+K", K::PoseCreator}}},
        {"Output", {{"AI Chat", "G", K::GeminiChat}, {"Image Output", "O", K::ImageOutput},
                    {"Video Output", "Shift+O", K::VideoOutput}}},
        {"AI Tools", {{"AI Chat", "G", K::GeminiChat}, {"Image Analyzer", "", K::ImageAnalyzer},
                      {"Translator", "L", K::Translator}, {"ComfyUI", "Shift+U", K::ComfyWorkflow}}},
        {"3D Models", {{"3D Generator", "Shift+T", K::ThreeDGenerator}, {"3D Viewer", "Shift+D", K::ThreeDViewer},
                       {"Batch Prepare", "Shift+B", K::BatchPrepare}}},
        {"Scripts", {{"Script Generator", "Shift+G", K::ScriptGenerator}, {"Script Viewer", "", K::ScriptViewer}}},
        {"Video", {{"Video Processor", "Shift+P", K::VideoPromptProcessor}, {"Video Editor", "E", K::VideoEditor}}},
        {"Games", {{"Mini Games", "Shift+M", K::DataProtection}}}};
    for (const auto &group : nodeGroups) {
        QMenu *groupMenu = nodesMenu->addMenu(group.title);
        for (const auto &node : group.nodes) {
            QString text = node.title;
            if (*node.keys)
                text += QString("\t") + node.keys;
            const auto kind = node.kind;
            groupMenu->addAction(text, [this, kind]() { m_canvasWidget->spawnNode(kind, Canvas::Point2D{0, 0}); });
        }
    }
    nodesMenu->addSeparator();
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
    // Same as the header's window size button: 1024 x 768 -> 1920 x 1080 -> 960 x 1080.
    auto* windowSizeAction=viewMenu->addAction(
        "🗔 Cycle &Window Size", [this]() { cycleWindowSize(); }, QKeySequence("Shift+Space"));
    UI::ShortcutRegistry::instance().bind(windowSizeAction,"app.window_size","Общие");
    UI::ShortcutRegistry::instance().bind(taskPanelAction,"app.task_panel","Общие");
    UI::ShortcutRegistry::instance().bind(historyPanelAction,"app.history_panel","Общие");
    viewMenu->addAction(
        "💡 &Preset & Prompt Catalog...",
        [this]() {
            // Same window and spawn/drag-drop wiring as the Ctrl+Space catalog.
            if (!m_catalogModal || !m_catalogModal->isVisible())
                toggleCatalog();
            else {
                m_catalogModal->raise();
                m_catalogModal->activateWindow();
            }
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

    // Tools Menu: standalone ecosystem applications.
    QMenu *toolsMenu = mb->addMenu("&Tools");
    toolsMenu->addAction("MeshFlow Pipeline Manager", this, [this]() { MeshFlowLauncher::launch(this); });
    toolsMenu->addSeparator();
    // The same actions as the header buttons and global shortcuts.
    toolsMenu->addAction("Clipboard HUB", this, [this]() { showClipboardHub(); });
    toolsMenu->addAction("Screenshot Area", this, [this]() { startRegionScreenshot(); });
    toolsMenu->addAction("Screenshot Full Screen", this, [this]() { startFullScreenshot(); });
    toolsMenu->addAction("Image Editor", this, [this]() { emit m_appHeader->imageEditorRequested(); });
    toolsMenu->addAction("Standalone Image Viewer", this, [this]() {
        const QFileInfo exe(QDir(QCoreApplication::applicationDirPath()).filePath("PromptModifierImageViewer.exe"));
        if (!exe.isFile() || !QProcess::startDetached(exe.absoluteFilePath(), {}, exe.absolutePath()))
            QMessageBox::warning(this, "Image Viewer",
                                 QString("PromptModifierImageViewer.exe was not found or could not start:\n%1")
                                     .arg(QDir::toNativeSeparators(exe.absoluteFilePath())));
    });
    toolsMenu->addSeparator();
    toolsMenu->addAction("MeshFlow Executable Path...", this, [this]() { MeshFlowLauncher::chooseExecutable(this); });
    QAction *reuseMeshFlow = toolsMenu->addAction("Reuse Running MeshFlow Window");
    reuseMeshFlow->setCheckable(true);
    reuseMeshFlow->setChecked(MeshFlowLauncher::reuseRunningWindow());
    connect(reuseMeshFlow, &QAction::toggled, this, [](bool on) { MeshFlowLauncher::setReuseRunningWindow(on); });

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
        {"Open Project...", IconType::Folder}, {"Save Project As...", IconType::Save}, {"Save Canvas As...", IconType::Save},
        {"Clear Canvas", IconType::ClearCacheBroom}, {"Exit", IconType::WinClose},
        {"Undo", IconType::Undo}, {"Redo", IconType::Redo}, {"Copy Selection", IconType::Copy},
        {"Duplicate Selection", IconType::Stack}, {"Paste", IconType::ClipboardPaste},
        {"Select All", IconType::SelectMarquee}, {"Delete Selected", IconType::TrashCan},
        {"Align Selected Nodes", IconType::GridDots},
        {"AI Image Editor", IconType::Camera}, {"Text Input", IconType::LetterT},
        {"Image Viewer", IconType::Eye}, {"Image Input", IconType::Image},
        {"Prompt Processor", IconType::Stack}, {"Image Output", IconType::Image},
        {"Character Card", IconType::LetterA}, {"Image Analyzer", IconType::CropPen},
        {"Translator", IconType::MoreDots}, {"AI Chat", IconType::LetterA},
        {"Note", IconType::PromptDoc}, {"Reroute Dot", IconType::RerouteFast},
        {"Тестовая стеклянная панель", IconType::PanelAnimationBg},
        {"Toggle Full Screen", IconType::FullscreenBox}, {"Frame Selection / All", IconType::Crosshair},
        {"Reset Zoom (100%)", IconType::ResetCanvasLoop}, {"Zoom In", IconType::Plus}, {"Zoom Out", IconType::Minus},
        {"Graph Statistics & Telemetry...", IconType::StatusToggleBars}, {"Task Queue...", IconType::QueueDrawerDoc},
        {"Generation History...", IconType::HistoryClock}, {"Preset & Prompt Catalog...", IconType::SparkleLogo},
        {"Debug Console Log...", IconType::TerminalConsole}, {"Toggle Performance HUD (F3)", IconType::GenerationBolt},
        {"API Keys & AI Config...", IconType::SettingsGear}, {"Controls & Shortcuts...", IconType::HelpQuestion},
        {"About PromptModifier2", IconType::SparkleLogo},
        {"MeshFlow Pipeline Manager", IconType::Cube3D}, {"MeshFlow Executable Path...", IconType::Folder},
        {"Reuse Running MeshFlow Window", IconType::Stack},
        {"Clipboard HUB", IconType::Copy}, {"Screenshot Area", IconType::Camera},
        {"Screenshot Full Screen", IconType::FullscreenBox}, {"Standalone Image Viewer", IconType::Eye},
        {"General", IconType::Lines}, {"Input", IconType::Image}, {"Processing", IconType::Stack}, {"Character", IconType::User},
        {"Output", IconType::Image}, {"AI Tools", IconType::SparkleLogo}, {"3D Models", IconType::Cube3D},
        {"Scripts", IconType::Document}, {"Video", IconType::VideoPlay}, {"Games", IconType::Gamepad},
        {"Data Reader", IconType::Eye}, {"Media Viewer", IconType::VideoPlay}, {"Prompt Sequence", IconType::Stack},
        {"Image Editor", IconType::Camera}, {"Prompt Analyzer", IconType::LetterA}, {"Prompt Sanitizer", IconType::ClearCacheBroom},
        {"Character Analyzer", IconType::Eye}, {"Character Generator", IconType::User}, {"Pose Creator", IconType::User},
        {"Video Output", IconType::VideoPlay}, {"ComfyUI", IconType::GenerationBolt}, {"3D Generator", IconType::Cube3D},
        {"3D Viewer", IconType::Cube3D}, {"Batch Prepare", IconType::Stack}, {"Script Generator", IconType::Document},
        {"Script Viewer", IconType::Document}, {"Video Processor", IconType::FilmReel}, {"Video Editor", IconType::VideoPlay},
        {"Mini Games", IconType::Gamepad}};
    const auto decorate = [](auto &&self, QMenu *menu) -> void {
        for (auto *action : menu->actions()) {
            if (action->isSeparator())
                continue;
            auto text = action->text();
            text.remove(QRegularExpression("^[^\\p{L}&]+"));
            action->setText(text);
            QString key = text.section('\t', 0, 0);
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
