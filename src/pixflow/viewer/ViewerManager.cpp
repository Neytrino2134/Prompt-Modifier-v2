#include "ViewerManager.h"
#include <QTimer>

namespace QuickCanvas {

ViewerManager& ViewerManager::instance() {
    static ViewerManager s_instance;
    return s_instance;
}

MiniImageViewer* ViewerManager::openViewer(const QImage& image, const QString& title) {
    auto viewer = std::make_unique<MiniImageViewer>(image, title);
    MiniImageViewer* rawPtr = viewer.get();

    connect(viewer.get(), &MiniImageViewer::openInEditorRequested,
            this, &ViewerManager::openInEditorRequested);

    connect(viewer.get(), &MiniImageViewer::closed, this, [this](MiniImageViewer* closedViewer) {
        QTimer::singleShot(0, this, [this, closedViewer]() {
            std::erase_if(m_viewers, [closedViewer](const std::unique_ptr<MiniImageViewer>& v) {
                return v.get() == closedViewer;
            });
        });
    });

    viewer->show();
    m_viewers.push_back(std::move(viewer));
    return rawPtr;
}

void ViewerManager::closeAll() {
    for (auto& viewer : m_viewers) {
        if (viewer) viewer->close();
    }
    m_viewers.clear();
}

} // namespace QuickCanvas
