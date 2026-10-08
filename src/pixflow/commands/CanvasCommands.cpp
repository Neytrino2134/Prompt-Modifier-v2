#include "CanvasCommands.h"

namespace QuickCanvas {

// Move Layer Command
MoveLayerCommand::MoveLayerCommand(std::shared_ptr<Layer> layer, const QPointF& oldPos, const QPointF& newPos, QUndoCommand* parent)
    : QUndoCommand("Перемещение слоя", parent), m_layer(layer), m_oldPos(oldPos), m_newPos(newPos) {}

void MoveLayerCommand::undo() {
    if (m_layer) {
        m_layer->setPosition(m_oldPos);
    }
}

void MoveLayerCommand::redo() {
    if (m_layer) {
        m_layer->setPosition(m_newPos);
    }
}

// Add Layer Command
AddLayerCommand::AddLayerCommand(Document* doc, std::shared_ptr<Layer> layer, int index, QUndoCommand* parent)
    : QUndoCommand("Добавление слоя", parent), m_doc(doc), m_layer(layer), m_index(index) {}

void AddLayerCommand::undo() {
    if (m_doc && m_layer) {
        m_doc->getLayerStack().removeLayer(m_layer);
    }
}

void AddLayerCommand::redo() {
    if (m_doc && m_layer) {
        if (m_index >= 0) {
            m_doc->getLayerStack().insertLayer(m_index, m_layer);
        } else {
            m_doc->getLayerStack().addLayer(m_layer);
        }
    }
}

// Delete Layer Command
DeleteLayerCommand::DeleteLayerCommand(Document* doc, std::shared_ptr<Layer> layer, QUndoCommand* parent)
    : QUndoCommand("Удаление слоя", parent), m_doc(doc), m_layer(layer) {
    if (m_doc && m_layer) {
        m_originalIndex = m_doc->getLayerStack().indexOf(m_layer);
    } else {
        m_originalIndex = -1;
    }
}

void DeleteLayerCommand::undo() {
    if (m_doc && m_layer && m_originalIndex >= 0) {
        m_doc->getLayerStack().insertLayer(m_originalIndex, m_layer);
    }
}

void DeleteLayerCommand::redo() {
    if (m_doc && m_layer) {
        m_doc->getLayerStack().removeLayer(m_layer);
    }
}

// Bitmap Edit Command
BitmapEditCommand::BitmapEditCommand(std::shared_ptr<BitmapLayer> layer, const QImage& oldImage, const QImage& newImage, const QString& text, QUndoCommand* parent)
    : QUndoCommand(text, parent), m_layer(layer), m_oldImage(oldImage), m_newImage(newImage) {}

void BitmapEditCommand::undo() {
    if (m_layer) {
        m_layer->setImage(m_oldImage);
    }
}

void BitmapEditCommand::redo() {
    if (m_layer) {
        m_layer->setImage(m_newImage);
    }
}

// Selection Command
SelectionCommand::SelectionCommand(Document* doc, const QImage& oldMask, const QImage& newMask, QUndoCommand* parent)
    : QUndoCommand("Изменение выделения", parent), m_doc(doc), m_oldMask(oldMask), m_newMask(newMask) {}

void SelectionCommand::undo() {
    if (m_doc) {
        m_doc->getSelectionMask().getMaskImage() = m_oldMask;
        emit m_doc->contentChanged();
    }
}

void SelectionCommand::redo() {
    if (m_doc) {
        m_doc->getSelectionMask().getMaskImage() = m_newMask;
        emit m_doc->contentChanged();
    }
}

} // namespace QuickCanvas
