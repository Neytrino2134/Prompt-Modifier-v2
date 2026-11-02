#include "CanvasWidgetSupport.h"
#include "app/GenerationOptionPanel.h"
#include "app/PromptCatalogMenu.h"
#include "services/ModelCatalog.h"

namespace UI {

void CanvasWidget::openPromptLibrary(std::shared_ptr<Canvas::NodeEntity> node) {
    UI::PromptLibraryDialog dialog(
        QString::fromStdString(node->getContentText()),
        [this, node](QString text) {
            if (m_scene.getEntity(node->getId()) != node)
                return;
            auto current = QString::fromStdString(node->getKind()==Canvas::NodeKind::ImageOutput && node->getProperty("output_live_prompt","0")=="1"?node->getProperty("output_local_prompt",""):node->getContentText()).trimmed();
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

void CanvasWidget::showPromptCatalogMenuUnder(const std::shared_ptr<Canvas::NodeEntity> &node,
                                              const QRectF &control) {
    if (!node)
        return;
    const auto bounds = node->getBounds();
    const auto screen = m_camera.worldToScreen(bounds.x + float(control.left()), bounds.y + float(control.bottom()) + 2,
                                               float(width()), float(height()));
    showPromptCatalogMenu(node, QPoint(qRound(screen.x), qRound(screen.y)));
}

void CanvasWidget::showPromptCatalogMenu(const std::shared_ptr<Canvas::NodeEntity> &node,
                                         const QPoint &screenPos) {
    if (!node)
        return;
    PromptCatalogMenu menu(Services::PromptLibrary::instance(), this);
    applyGlassSurface(&menu, 10.0f);
    menu.place(mapToGlobal(screenPos));
    if (menu.exec() == QDialog::Accepted) {
        if (!menu.selection.isEmpty()) {
            if (m_scene.getEntity(node->getId()) != node)
                return;
            m_textController.finishEditing(m_scene);
            auto current = QString::fromStdString(node->getKind()==Canvas::NodeKind::ImageOutput && node->getProperty("output_live_prompt","0")=="1"?node->getProperty("output_local_prompt",""):node->getContentText());
            if (!current.isEmpty())
                current += "\n";
            m_commandHistory.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(
                node, (current + menu.selection).toStdString()));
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
    menu.setTitle("Prompt Library");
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
        auto cur = QString::fromStdString(node->getKind()==Canvas::NodeKind::ImageOutput && node->getProperty("output_live_prompt","0")=="1"?node->getProperty("output_local_prompt",""):node->getContentText()).trimmed();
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

void CanvasWidget::showProviderMenu(const std::shared_ptr<Canvas::NodeEntity> &node,
                                    const QPoint &screenPos) {
    if (!node)
        return;
    GlassMenu menu(this);
    menu.setTitle("Provider");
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
