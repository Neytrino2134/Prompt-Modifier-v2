#include "TextTool.h"
#include "ToolManager.h"
#include "../document/Document.h"
#include "../layers/TextLayer.h"
#include "../commands/CanvasCommands.h"
#include <QInputDialog>

namespace QuickCanvas {

TextTool::TextTool(ToolManager* toolManager) : m_toolManager(toolManager) {}

void TextTool::mousePress(Document* doc, const QPointF& docPos, QMouseEvent* event) {
    if (!doc || event->button() != Qt::LeftButton) return;

    // Check if clicked an existing text layer
    auto activeLayer = doc->getLayerStack().getActiveLayer();
    if (activeLayer && activeLayer->getType() == LayerType::Text && activeLayer->getBounds().contains(docPos)) {
        auto txt = std::dynamic_pointer_cast<TextLayer>(activeLayer);
        if (txt) {
            bool ok = false;
            QString newText = QInputDialog::getText(nullptr, "Редактирование текста", "Текст:", QLineEdit::Normal, txt->getText(), &ok);
            if (ok && !newText.isEmpty()) {
                txt->setText(newText);
                doc->setModified(true);
                emit doc->contentChanged();
            }
            return;
        }
    }

    // Create new Text Layer
    bool ok = false;
    QString initialText = QInputDialog::getText(nullptr, "Новый текст", "Введите текст:", QLineEdit::Normal, "Текст", &ok);
    if (ok && !initialText.isEmpty()) {
        auto textLayer = std::make_shared<TextLayer>(initialText, initialText);
        textLayer->setPosition(docPos);

        if (m_toolManager) {
            textLayer->setTextColor(m_toolManager->getForegroundColor());
            textLayer->setFont(m_toolManager->getFont());
        }

        doc->getUndoStack().push(new AddLayerCommand(doc, textLayer));
        doc->setModified(true);
        emit doc->contentChanged();
    }
}

} // namespace QuickCanvas
