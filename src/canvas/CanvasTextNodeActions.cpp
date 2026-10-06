#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::handleNoteMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float localX,
                                        float localY) {
    if (!node || node->isCollapsed())
        return;
    auto state = Core::Text::NoteNodeState::fromNode(*node);
    float nw = node->getBounds().width;
    float contentW = nw - 20.0f;
    float contentY = node->getHeaderHeight() + 6.0f;

    // 1. Top Tabs
    float tabY = contentY;
    float tabH = 26.0f;
    float tabW = (contentW - 6.0f) * 0.5f;
    QRectF noteTabRect(10.0f, tabY, tabW, tabH);
    QRectF refTabRect(noteTabRect.right() + 6.0f, tabY, tabW, tabH);

    if (noteTabRect.contains(localX, localY)) {
        state.activeTab = "note";
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    if (refTabRect.contains(localX, localY)) {
        state.activeTab = "reference";
        state.saveToNode(*node);
        m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
        update();
        return;
    }

    if (state.activeTab != "reference") {
        // 2. Library Dropdown Button
        float libY = tabY + tabH + 4.0f;
        float libH = 24.0f;
        QRectF libRect(10.0f, libY, contentW, libH);
        if (libRect.contains(localX, localY)) {
            showLibraryDropdownMenu(node, mapFromGlobal(QCursor::pos()));
            return;
        }

        // 3. Formatting Toolbar
        float fmtY = libY + libH + 4.0f;
        float fmtH = 24.0f;
        QRectF fmtRect(10.0f, fmtY, contentW, fmtH);
        if (fmtRect.contains(localX, localY)) {
            // (a) Font Size: [- 14 +]
            float curFmtX = 14.0f;
            QRectF decBtn(curFmtX, fmtY + 3.0f, 16.0f, 18.0f);
            curFmtX += 18.0f;
            QRectF szLbl(curFmtX, fmtY + 3.0f, 20.0f, 18.0f);
            curFmtX += 22.0f;
            QRectF incBtn(curFmtX, fmtY + 3.0f, 16.0f, 18.0f);

            if (decBtn.contains(localX, localY)) {
                state.style.fontSize = std::max(10, state.style.fontSize - 2);
                state.saveToNode(*node);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return;
            }
            if (incBtn.contains(localX, localY)) {
                state.style.fontSize = std::min(72, state.style.fontSize + 2);
                state.saveToNode(*node);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return;
            }

            // (b) Bold [B] & Italic [I]
            curFmtX += 25.0f;
            QRectF boldBtn(curFmtX, fmtY + 3.0f, 18.0f, 18.0f);
            curFmtX += 21.0f;
            QRectF italicBtn(curFmtX, fmtY + 3.0f, 18.0f, 18.0f);

            if (boldBtn.contains(localX, localY)) {
                state.style.isBold = !state.style.isBold;
                state.saveToNode(*node);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return;
            }
            if (italicBtn.contains(localX, localY)) {
                state.style.isItalic = !state.style.isItalic;
                state.saveToNode(*node);
                m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                update();
                return;
            }

            // (c) Alignment: [L] [C] [R]
            curFmtX += 27.0f;
            const char *aligns[] = {"left", "center", "right"};
            for (int a = 0; a < 3; ++a) {
                QRectF alBtn(curFmtX, fmtY + 3.0f, 17.0f, 18.0f);
                if (alBtn.contains(localX, localY)) {
                    state.style.textAlign = aligns[a];
                    state.saveToNode(*node);
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                    update();
                    return;
                }
                curFmtX += 19.0f;
            }

            // (d) Color Swatches (9 dots)
            curFmtX += 8.0f;
            static const std::vector<const char *> noteColors = {"#ffffff", "#9ca3af", "#ef4444",
                                                                 "#f97316", "#facc15", "#22d3ee",
                                                                 "#3b82f6", "#a855f7", "#10b981"};
            for (size_t c = 0; c < noteColors.size() && curFmtX + 12.0f <= fmtRect.right() - 2.0f; ++c) {
                QRectF dotR(curFmtX, fmtY + 6.0f, 11.0f, 11.0f);
                if (dotR.contains(localX, localY)) {
                    state.style.color = noteColors[c];
                    state.saveToNode(*node);
                    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
                    update();
                    return;
                }
                curFmtX += 14.0f;
            }
            return;
        }

        // 4. Hit test text field
        auto fields = Canvas::NodeLayout::getTextFields(*node);
        for (const auto &f : fields) {
            if (f.fieldKey == "content" && f.bounds.contains(localX, localY)) {
                startInNodeTextEdit(node, "content", QPointF(localX, localY));
                return;
            }
        }
    }
}

bool CanvasWidget::handleTextInputBodyPress(const std::shared_ptr<Canvas::NodeEntity> &hitNode, float localX,
                                            float localY, QMouseEvent *event,
                                            const Canvas::Point2D &worldPos) {
    const float nw = hitNode->getBounds().width;
    const float hdrH = hitNode->getHeaderHeight();
    float contentW = nw - 20.0f;
    float btnW = 24.0f;
    float btnGap = 4.0f;
    float rightButtonsW = 3 * btnW + 2 * btnGap;
    float libW = std::max(80.0f, contentW - rightButtonsW - 8.0f);
    float libH = 26.0f;

    if (localY >= hdrH + 6.0f && localY <= hdrH + 6.0f + libH) {
        // 1. Library Dropdown Button (left)
        if (localX >= 10.0f && localX <= 10.0f + libW) {
            showLibraryDropdownMenu(hitNode, event->pos());
            return true;
        }

        // 2. Right Action Buttons: [+] [🗘] [🎤]
        float btnStartX = 10.0f + contentW - rightButtonsW;
        // (1) [+] Add to Library
        if (localX >= btnStartX && localX <= btnStartX + btnW) {
            openPromptLibrary(hitNode);
            return true;
        }
        // (2) [🗘] Shuffle / Random Keyword
        float randX = btnStartX + btnW + btnGap;
        if (localX >= randX && localX <= randX + btnW) {
            static const std::vector<std::string> keywords = {
                "cyberpunk samurai", "neon city rain reflections",
                "8k resolution",     "cinematic lighting",
                "octane render",     "photorealistic",
                "volumetric fog",    "dramatic lighting",
                "hyperdetailed",     "unreal engine 5",
                "concept art",       "matte painting",
                "masterpiece"};
            static size_t kwIdx = 0;
            std::string kw = keywords[kwIdx % keywords.size()];
            kwIdx++;

            std::string cur = hitNode->getContentText();
            if (!cur.empty())
                cur += ", ";
            cur += kw;
            hitNode->setContentText(cur);
            hitNode->markDirty();
            m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
            update();
            emit statusMessageChanged("Added creative keyword: " + QString::fromStdString(kw));
            return true;
        }
        // (3) [🎤] Dictate / Mic
        float micX = randX + btnW + btnGap;
        if (localX >= micX && localX <= micX + btnW) {
            emit statusMessageChanged("Dictation recording started...");
            return true;
        }
    } else {
        // Single click on Text Area -> Start in-node text editing!
        startInNodeTextEdit(hitNode, "content", QPointF(localX, localY));
        return true;
    }
    return false;
}

} // namespace UI
