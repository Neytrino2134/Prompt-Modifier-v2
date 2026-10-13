#include "CanvasWidgetSupport.h"
#include "TextInputLayout.h"
#include "../app/PromptLibraryPanel.h"
#include "../app/DictationDialog.h"
#include <QScopeGuard>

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
    const Canvas::TextInputLayout layout(*hitNode);
    const int control = layout.hit(QPointF(localX, localY));
    auto append = [this, hitNode](const QString& text, const QString& separator=QStringLiteral("\n")) {
        if (text.trimmed().isEmpty() || m_scene.getEntity(hitNode->getId()) != hitNode) return;
        m_textController.finishEditing(m_scene);
        auto current = QString::fromStdString(hitNode->getContentText());
        if (!current.isEmpty()) current += separator;
        m_commandHistory.executeCommand(std::make_unique<Commands::EditNodeTextCommand>(hitNode, (current + text).toStdString()));
        m_imageRenderer->getNodeUiRenderer().invalidateNode(hitNode->getId());
        update();
    };
    if (control == 0) {
        showPromptCatalogMenu(hitNode, event->pos());
        return true;
    }
    if (control == 4) {
        PromptLibraryPanel panel(Services::PromptLibrary::instance(), this);
        panel.place(mapToGlobal(event->pos()));
        if (panel.exec() == QDialog::Accepted) append(panel.selection);
        return true;
    }
    if (control == 1) { openPromptLibrary(hitNode); return true; }
    if (control == 2) {
        static const QStringList keywords = {"cyberpunk samurai", "neon city rain reflections", "8k resolution", "cinematic lighting", "octane render", "photorealistic", "volumetric fog", "dramatic lighting", "hyperdetailed", "unreal engine 5", "concept art", "matte painting", "masterpiece"};
        static int index = 0;
        append(keywords[index++ % keywords.size()], ", ");
        return true;
    }
    if (control == 3) {
        for (auto* existing : findChildren<QDialog*>("DictationDialog")) {
            if (existing->property("dictationNode").toULongLong() == hitNode->getId()) { existing->show(); existing->raise(); existing->activateWindow(); return true; }
        }
        auto* dialog = new DictationDialog(this);
        dialog->setProperty("dictationNode", QVariant::fromValue(qulonglong(hitNode->getId())));
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        connect(dialog, &QDialog::accepted, this, [dialog, append]{ append(dialog->transcript()); });
        dialog->show();
        return true;
    }
    if (layout.field().contains(localX, localY)) {
        startInNodeTextEdit(hitNode, "content", QPointF(localX, localY));
        return true;
    }
    return false;
}

bool CanvasWidget::verifyTextInputInteractions(QString* error) {
    auto fail=[error](const char* message){if(error)*error=QString::fromUtf8(message);return false;};
    const auto camera=m_camera;const auto tool=m_currentTool;
    auto node=Canvas::NodeFactory::createTextInputNode(m_scene.generateId(),10000,10000);
    node->setContentText("Existing prompt");m_scene.addEntity(node);m_scene.bringToFront(node->getId());setActiveTool(CanvasTool::Edit);
    const auto cleanup=qScopeGuard([&]{for(auto* dialog:findChildren<QDialog*>("DictationDialog"))dialog->close();m_scene.removeEntity(node->getId());m_commandHistory.clear();m_camera=camera;setActiveTool(tool);});
    m_camera.frameRect(node->getBounds(),width(),height());const Canvas::TextInputLayout layout(*node);
    const auto rect=layout.action(2);const auto bounds=node->getBounds();const auto screen=m_camera.worldToScreen(bounds.x+float(rect.center().x()),bounds.y+float(rect.center().y()),width(),height());const QPointF point(screen.x,screen.y);
    auto click=[&]{QMouseEvent press(QEvent::MouseButtonPress,point,mapToGlobal(point.toPoint()),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);mousePressEvent(&press);QMouseEvent release(QEvent::MouseButtonRelease,point,mapToGlobal(point.toPoint()),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);mouseReleaseEvent(&release);};
    click();auto* dialog=dynamic_cast<DictationDialog*>(findChild<QDialog*>("DictationDialog"));
    if(!dialog || !dialog->isVisible())return fail("Text microphone hit did not open dictation.");
    click();if(findChildren<QDialog*>("DictationDialog").size()!=1)return fail("Text microphone duplicated dictation window.");
    auto* preview=dialog->findChild<QPlainTextEdit*>("dictationPreview");auto* insert=dialog->findChild<QPushButton*>("dictationInsert");
    if(insert->isEnabled())return fail("Empty dictation can be inserted.");preview->setPlainText("Распознанная речь");if(!insert->isEnabled())return fail("Dictation cannot be inserted.");
    const auto review=qEnvironmentVariable("PM_UI_CAPTURE");if(!review.isEmpty())dialog->grab().save(review+"/text-dictation.png");insert->click();
    if(node->getContentText()!=std::string("Existing prompt\nРаспознанная речь"))return fail("Dictation replaced existing content.");
    m_commandHistory.undo();if(node->getContentText()!="Existing prompt")return fail("Dictation insertion cannot be undone.");
    return true;
}

} // namespace UI
