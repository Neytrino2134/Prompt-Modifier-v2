#include "CanvasWidgetSupport.h"
#include "DataReaderLayout.h"
#include "services/DataReaderPayload.h"
#include <QClipboard>
#include <QFile>
#include <QImageReader>

namespace UI {
void CanvasWidget::refreshDataReaders() {
    for (const auto &[id, entity] : m_scene.getAllEntities()) {
        const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(entity);
        if (!node || node->getKind() != Canvas::NodeKind::DataReader)
            continue;
        const bool connected = !Services::DataReaderPayload::inputs(m_scene, id).empty();
        if (!connected && node->getProperty("reader_live_connected", "0") != "1")
            continue;
        const auto previous = Core::Text::DataReaderNodeState::fromNode(*node);
        auto state = connected ? Services::DataReaderPayload::connected(m_scene, id)
                               : Core::Text::DataReaderNodeState{};
        if (state.text != previous.text || state.images != previous.images || state.mediaFiles != previous.mediaFiles) {
            if(m_textController.isActive()&&m_textController.getActiveNodeId()==id)
                m_textController.cancelEditing();
            state.selectedImageIndex = state.images.empty() ? 0
                                                            : std::clamp(previous.selectedImageIndex, 0,
                                                                         int(state.images.size()) - 1);
            state.saveToNode(*node);
            m_imageRenderer->getNodeUiRenderer().invalidateNode(id);
        }
        node->setProperty("reader_live_connected", connected ? "1" : "0");
    }
}
void CanvasWidget::handleDataReaderMousePress(const std::shared_ptr<Canvas::NodeEntity> &node, float x,
                                              float y) {
    if (!node || node->isCollapsed())
        return;
    const Canvas::DataReaderLayout layout(*node);
    const QPointF point(x, y);
    const int control = layout.hit(point);
    auto state = Core::Text::DataReaderNodeState::fromNode(*node);
    if(layout.showMedia&&!(control>=0&&control<=3)){handleMediaViewerMousePress(node,x,y);return;}
    if (control >= 0 && control <= 3) {
        finishInNodeTextEdit();
        node->setProperty("reader_view", std::to_string(control));m_readerProjectionDirty=true;
    } else if (control == layout.Refresh) {
        triggerDataReaderRun(node);
        return;
    } else if (control == layout.Copy) {
        QStringList paths;
        for (const auto &path : state.images)
            paths << QString::fromStdString(path);
        const auto copied =
            !state.text.empty() && !state.images.empty()
                ? QString::fromUtf8(QJsonDocument(QJsonObject{{"text", QString::fromStdString(state.text)},
                                                              {"images", QJsonArray::fromStringList(paths)}})
                                        .toJson(QJsonDocument::Indented))
                : (state.text.empty() ? paths.join('\n') : QString::fromStdString(state.text));
        QApplication::clipboard()->setText(copied);
        emit statusMessageChanged("Data Reader copied to clipboard");
        return;
    } else if (control == layout.Previous || control == layout.Next || control >= layout.Thumbnail) {
        state.selectedImageIndex = control >= layout.Thumbnail
                                       ? control - layout.Thumbnail
                                       : std::clamp(layout.selected + (control == layout.Next ? 1 : -1), 0,
                                                    std::max(0, layout.count - 1));
        state.saveToNode(*node);
    } else if (layout.showText && layout.text().contains(point)) {
        startInNodeTextEdit(node, "content", point);
        return;
    } else
        return;
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}
void CanvasWidget::triggerDataReaderRun(const std::shared_ptr<Canvas::NodeEntity> &node) {
    if (!node)
        return;
    if (!Services::DataReaderPayload::inputs(m_scene, node->getId()).empty()) {
        m_readerProjectionDirty = true;
        refreshDataReaders();
    } else {
        const auto path = QString::fromStdString(node->getProperty("file_path", ""));
        if (!path.isEmpty()) {
            Core::Text::DataReaderNodeState state;
            if(Services::MediaFiles::supported(path)){state.mediaFiles={path.toStdString()};state.mediaUrl=path.toStdString();}else if (QImageReader(path).canRead())
                state.images = {path.toStdString()};
            else {
                QFile file(path);
                if (!file.open(QIODevice::ReadOnly) || file.size() > 16 * 1024 * 1024) {
                    emit statusMessageChanged("Cannot read data file");
                    return;
                }
                state.text = QString::fromUtf8(file.readAll()).toStdString();
            }
            state.saveToNode(*node);
        }
    }
    m_imageRenderer->getNodeUiRenderer().invalidateNode(node->getId());
    update();
}
} // namespace UI
