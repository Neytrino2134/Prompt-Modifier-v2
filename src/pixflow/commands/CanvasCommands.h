#pragma once

#include <QUndoCommand>
#include <memory>
#include <QPointF>
#include <QImage>
#include "../document/Document.h"
#include "../layers/Layer.h"
#include "../layers/BitmapLayer.h"

namespace QuickCanvas {

class MoveLayerCommand : public QUndoCommand {
public:
    MoveLayerCommand(std::shared_ptr<Layer> layer, const QPointF& oldPos, const QPointF& newPos, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    std::shared_ptr<Layer> m_layer;
    QPointF m_oldPos;
    QPointF m_newPos;
};

class AddLayerCommand : public QUndoCommand {
public:
    AddLayerCommand(Document* doc, std::shared_ptr<Layer> layer, int index = -1, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    Document* m_doc;
    std::shared_ptr<Layer> m_layer;
    int m_index;
};

class DeleteLayerCommand : public QUndoCommand {
public:
    DeleteLayerCommand(Document* doc, std::shared_ptr<Layer> layer, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    Document* m_doc;
    std::shared_ptr<Layer> m_layer;
    int m_originalIndex;
};

class BitmapEditCommand : public QUndoCommand {
public:
    BitmapEditCommand(std::shared_ptr<BitmapLayer> layer, const QImage& oldImage, const QImage& newImage, const QString& text = "Редактирование слоя", QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    std::shared_ptr<BitmapLayer> m_layer;
    QImage m_oldImage;
    QImage m_newImage;
};

class SelectionCommand : public QUndoCommand {
public:
    SelectionCommand(Document* doc, const QImage& oldMask, const QImage& newMask, QUndoCommand* parent = nullptr);
    void undo() override;
    void redo() override;

private:
    Document* m_doc;
    QImage m_oldMask;
    QImage m_newMask;
};

} // namespace QuickCanvas
