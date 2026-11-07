#include "CanvasWidgetSupport.h"
#include "ImageInputLayout.h"

namespace UI {

void CanvasWidget::frameSelectionOrAll() {
    auto selected = m_scene.getSelectedEntities();
    Canvas::Rect bounds;

    if (!selected.empty()) {
        float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
        for (const auto &ent : selected) {
            const auto node = std::dynamic_pointer_cast<Canvas::NodeEntity>(ent);
            const Canvas::Rect b = node && node->isHosted() ? node->ghostBounds() : ent->getBounds();
            minX = std::min(minX, b.left());
            minY = std::min(minY, b.top());
            maxX = std::max(maxX, b.right());
            maxY = std::max(maxY, b.bottom());
        }
        bounds = Canvas::Rect{minX, minY, maxX - minX, maxY - minY};
    } else {
        bounds = m_scene.computeTotalBounds();
    }

    float w = static_cast<float>(width());
    float h = static_cast<float>(height());
    m_camera.frameRect(bounds, w, h, 0.15f);
    emit zoomChanged(m_camera.getZoom());
    update();
}

void CanvasWidget::deleteSelected() {
    deleteSelectedArrows();
    auto selected = m_scene.getSelectedEntities();
    if (selected.empty())
        return;

    if(selected.size()==1) {
        const auto node=std::dynamic_pointer_cast<Canvas::NodeEntity>(selected.front());
        if(node && node->getKind()==Canvas::NodeKind::ImageInput && node->getImageInputMode()==2) {
            if(node->getSelectedFrameIndex()>=0 && node->getSelectedFrameIndex()<int(node->getFrameItems().size())) {
                const auto point=Canvas::ImageInputLayout(*node).frameAction(2).center();
                handleImageInputSettingsPress(node,float(point.x()),float(point.y()),nullptr,{});
            }
            return;
        }
    }

    size_t count = selected.size();
    m_commandHistory.executeCommand(
        std::make_unique<Commands::DeleteEntitiesCommand>(&m_scene, std::move(selected)));
    Services::AudioService::instance().playSound(Services::SoundEffect::WireCut);
    emit statusMessageChanged(QString("Deleted %1 entities").arg(count));
}

void CanvasWidget::spawnBenchmarkGrid(int count) {
    m_scene.clearSelection();
    Debug::BenchmarkGenerator::generateBenchmarkGrid(m_scene, m_imageLoader, count, 0.0f, 0.0f);
    frameSelectionOrAll();
    emit statusMessageChanged(QString("Spawned benchmark grid with %1 entities").arg(count));
}

void CanvasWidget::alignSelectedNodes(NodeAlignMode mode) {
    Canvas::alignSelectedEntities(m_scene, m_commandHistory, mode,
                                  [this](const QString &message) { emit statusMessageChanged(message); });
}

} // namespace UI
