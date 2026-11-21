#include "ImageOutputLayout.h"
#include "CanvasWidgetSupport.h"
#include "app/TextPromptDialog.h"

namespace UI {

bool CanvasWidget::handleNodeHeaderPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode, float localX,
                                         float localY, QMouseEvent *event, const Canvas::Point2D &worldPos) {
    const float nw = hitNode->getBounds().width, hdrH = hitNode->getHeaderHeight();
    if (hitNode->getKind() == Canvas::NodeKind::RerouteDot) {
        finishInNodeTextEdit();
        m_isDraggingEntities = true;
        m_dragStartWorldPos = worldPos;
        m_draggingInitialPositions.clear();
        setCursor(Qt::ClosedHandCursor);
        for (const auto &entity : m_scene.getSelectedEntities())
            m_draggingInitialPositions.push_back(
                {entity->getId(), {entity->getBounds().x, entity->getBounds().y}});
        return true;
    }
    // The small restore control only appears on hover in headerless mode.
    if (!Canvas::NodePresentation::simple() && hitNode->isHeaderHidden() && Canvas::NodeHeaderLayout::restoreButton(nw).contains(localX, localY)) {
        finishInNodeTextEdit();
        m_commandHistory.executeCommand(
            std::make_unique<Commands::SetNodeHeaderHiddenCommand>(&m_scene, hitNode, false));
        update();
        return true;
    }
    // 1. Header Controls & Dragging (localY <= hdrH)
    if ((!hitNode->isHeaderHidden() || Canvas::NodePresentation::simple()) && localY <= hdrH) {
        finishInNodeTextEdit();
        const Canvas::NodeHeaderLayout headerLayout(nw, hitNode->headerHostControls());

        // Left side: Collapse Chevron
        if (headerLayout.button(10).contains(localX, localY)) {
            m_commandHistory.executeCommand(
                std::make_unique<Commands::CollapseNodeCommand>(&m_scene, hitNode));
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            emit statusMessageChanged(hitNode->isCollapsed() ? "Node collapsed" : "Node expanded");
            return true;
        }
        if (headerLayout.button(12).contains(localX, localY)) {
            m_commandHistory.executeCommand(
                std::make_unique<Commands::SetNodeHeaderHiddenCommand>(&m_scene, hitNode, true));
            update();
            return true;
        }
        // Left side: Pin Button
        if (headerLayout.button(11).contains(localX, localY)) {
            if (hitNode->isInWindow()) { // In a mini-app window the pin means "always on top".
                const bool onTop = hitNode->getProperty("window_on_top") != "1";
                hitNode->setProperty("window_on_top", onTop ? "1" : "0");
                layoutHostedNodes();
                m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                emit statusMessageChanged(onTop ? "Window pinned on top" : "Window unpinned");
                return true;
            }
            hitNode->setPinned(!hitNode->isPinned());
            m_scene.bringToFront(hitNode->getId());
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            emit statusMessageChanged(hitNode->isPinned() ? "Node pinned to top" : "Node unpinned");
            return true;
        }

        // AI Chat: the Flash / Pro switch sits in the header
        if (hitNode->getKind() == Canvas::NodeKind::GeminiChat) {
            const Canvas::ChatLayout chat(*hitNode);
            if (chat.switchInHeader) {
                const bool flash = chat.modelButton(false).contains(localX, localY), pro = chat.modelButton(true).contains(localX, localY);
                if (flash || pro) {
                    auto state = Core::Chat::ChatNodeState::fromNode(*hitNode);
                    state.model = pro ? "pro" : "flash";
                    state.saveToNode(*hitNode);
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                    update();
                    return true;
                }
            }
        }

        // Header Status Pills for ImageEditor (Auto-insert, Download)
        if (hitNode->getKind() == Canvas::NodeKind::ImageEditor && headerLayout.hasStatusPills()) {
            const auto insertPill = headerLayout.statusPill(0), downloadPill = headerLayout.statusPill(2);
            const float pillY = insertPill.y(), pillH = insertPill.height(), pill1X = insertPill.x(),
                        pill1W = insertPill.width(), pill3X = downloadPill.x(), pill3W = downloadPill.width();

            if (localY >= pillY && localY <= pillY + pillH) {
                if (localX >= pill1X && localX <= pill1X + pill1W) {
                    hitNode->setAutoInsertIntoNode(!hitNode->isAutoInsertIntoNode());
                    hitNode->markDirty();
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                    update();
                    emit statusMessageChanged(hitNode->isAutoInsertIntoNode() ? "Auto-insert into node: ON"
                                                                              : "Auto-insert into node: OFF");
                    return true;
                } else if (localX >= pill3X && localX <= pill3X + pill3W) {
                    exportEditorImages(hitNode, true);
                    return true;
                }
            }
        }

        if (headerLayout.button(Canvas::NodeHeaderLayout::toolsToggleId).contains(localX, localY)) {
            hitNode->setProperty("header_tools_hidden", headerLayout.toolsHidden ? "0" : "1");
            hitNode->setHeaderHeight(hitNode->getHeaderHeight());
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            return true;
        }
        if (const int hostButton = headerLayout.hitWindowButton(localX, localY); hostButton >= 0) {
            const int command = hostButton - Canvas::NodeHeaderLayout::windowButtonId;
            if (hitNode->isInWindow())
                hostWindowCommand(hitNode, command);
            else if (!hitNode->isHosted()) {
                if (hitNode->hostCommand(command) == 5)
                    enterNodeFocus(hitNode);
                else
                    dockNode(hitNode, hitNode->hostCommand(command) == 2 ? Canvas::DockSlot::Left : Canvas::DockSlot::Right);
            }
            else
                dockPanelCommand(hitNode, hitNode->hostCommand(command));
            return true;
        }
        // Copies of a docked/detached node go next to its canvas place, not its hosting slot.
        const auto canvasBounds = hitNode->isHosted() ? hitNode->restoreBounds() : hitNode->getBounds();
        // Action controls use the same rectangles as the painter.
        for (int i = 0; i < 10; ++i) {
            if (headerLayout.button(i).contains(localX, localY)) {
                switch (i) {
                case 0: { // Close ✕ (docked or detached: return the node to the canvas)
                    if (hitNode->isHosted()) {
                        returnNodeToCanvas(hitNode);
                        return true;
                    }
                    m_commandHistory.executeCommand(std::make_unique<Commands::DeleteEntitiesCommand>(
                        &m_scene, std::vector<std::shared_ptr<Canvas::CanvasEntity>>{hitNode}));
                    emit statusMessageChanged("Node closed");
                    return true;
                }
                case 1: { // Detach into a mini-app window ↗ (docked or detached: return to canvas)
                    if (hitNode->isHosted())
                        returnNodeToCanvas(hitNode);
                    else
                        detachNodeToWindow(hitNode);
                    return true;
                }
                case 2: { // Cut Connections ✂
                    auto connections = m_scene.getConnectionsForNode(hitNode->getId());
                    if (!connections.empty())
                        m_commandHistory.executeCommand(std::make_unique<Commands::ChangeConnectionsCommand>(
                            &m_scene, std::move(connections),
                            Commands::ChangeConnectionsCommand::Connections{}, "Disconnect Node"));
                    emit statusMessageChanged(QString("Severed connections for %1")
                                                  .arg(QString::fromStdString(hitNode->getTitle())));
                    return true;
                }
                case 3: { // Duplicate Node 🔲
                    Canvas::EntityId newId = m_scene.generateId();
                    auto cloned = Canvas::NodeFactory::createNode(
                        hitNode->getKind(), newId, canvasBounds.x + 30.0f,
                        canvasBounds.y + 30.0f, hitNode->getTitle());
                    if (cloned) {
                        m_scene.clearSelection();
                        cloned->setSelected(true);
                        std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = {cloned};
                        m_commandHistory.executeCommand(
                            std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(ents)));
                        emit statusMessageChanged("Duplicated node");
                    }
                    return true;
                }
                case 4: { // Duplicate with Content ➕
                    Canvas::EntityId newId = m_scene.generateId();
                    auto cloned = Canvas::NodeFactory::createNode(
                        hitNode->getKind(), newId, canvasBounds.x + 30.0f,
                        canvasBounds.y + 30.0f, hitNode->getTitle());
                    if (cloned) {
                        cloned->setContentText(hitNode->getContentText());
                        cloned->setImagePathA(hitNode->getImagePathA());
                        cloned->setImagePathB(hitNode->getImagePathB());
                        cloned->setOutputImagePath(hitNode->getOutputImagePath());
                        m_scene.clearSelection();
                        cloned->setSelected(true);
                        std::vector<std::shared_ptr<Canvas::CanvasEntity>> ents = {cloned};
                        m_commandHistory.executeCommand(
                            std::make_unique<Commands::AddEntitiesCommand>(&m_scene, std::move(ents)));
                        emit statusMessageChanged("Duplicated node with content");
                    }
                    return true;
                }
                case 5: { // Copy 📄
                    if(hitNode->getKind()==Canvas::NodeKind::ImageEditor) {
                        Canvas::CanvasScene copy;auto node=std::make_shared<Canvas::NodeEntity>(*hitNode);node->setSelected(true);copy.addEntity(node);
                        QApplication::clipboard()->setText(QString::fromUtf8(Serialization::SceneSerializer::serializeSelected(copy)));
                        emit statusMessageChanged("Copied AI Image Editor data");return true;
                    }
                    QString textToCopy = QString::fromStdString(hitNode->getContentText());
                    if (textToCopy.isEmpty())
                        textToCopy = QString::fromStdString(hitNode->getTitle());
                    QApplication::clipboard()->setText(textToCopy);
                    emit statusMessageChanged("Copied node content to clipboard");
                    return true;
                }
                case 6: { // Paste 📋
                    if(hitNode->getKind()==Canvas::NodeKind::ImageEditor && pasteIntoImageEditor(hitNode))return true;
                    QString clip = QApplication::clipboard()->text();
                    if (!clip.isEmpty()) {
                        hitNode->setContentText(clip.toStdString());
                        hitNode->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                        emit statusMessageChanged("Pasted content into node");
                    }
                    return true;
                }
                case 7: { // Clear 🗑
                    hitNode->setContentText("");
                    hitNode->setImagePathA("");
                    hitNode->setImagePathB("");
                    hitNode->setOutputImagePath("");
                    hitNode->markDirty();
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                    emit statusMessageChanged("Cleared node content");
                    return true;
                }
                case 8: { // Rename ✏
                    QString newTitle = QString::fromStdString(hitNode->getTitle());
                    if (promptText(this, I18n::text("Rename Node"), I18n::text("Enter new title for node:"), newTitle) &&
                        !newTitle.isEmpty()) {
                        hitNode->setTitle(newTitle.toStdString());
                        hitNode->markDirty();
                        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
                        emit statusMessageChanged("Renamed node to: " + newTitle);
                    }
                    return true;
                }
                case 9: { // Help ?
                    emit statusMessageChanged(
                        QString("Node: %1 (%2)")
                            .arg(QString::fromStdString(hitNode->getTitle()),
                                 QString::fromStdString(
                                     Canvas::NodeEntity::getNodeKindName(hitNode->getKind()))));
                    return true;
                }
                }
            }
        }

        // Clicking on header drag area -> initiate dragging
        m_isDraggingEntities = true;
        m_dragStartWorldPos = worldPos;
        m_draggingInitialPositions.clear();

        auto selected = m_scene.getSelectedEntities();
        for (const auto &sEnt : selected) {
            m_draggingInitialPositions.push_back(
                {sEnt->getId(), Canvas::Point2D{sEnt->getBounds().x, sEnt->getBounds().y}});
        }
        return true;
    }

    if (hitNode->isHeaderHidden() && (localY <= hdrH || localX <= 4 || localX >= nw - 4)) {
        finishInNodeTextEdit();
        m_isDraggingEntities = true;
        m_dragStartWorldPos = worldPos;
        m_draggingInitialPositions.clear();
        setCursor(Qt::ClosedHandCursor);
        for (const auto &entity : m_scene.getSelectedEntities())
            m_draggingInitialPositions.push_back(
                {entity->getId(), {entity->getBounds().x, entity->getBounds().y}});
        return true;
    }

    return false;
}

} // namespace UI
