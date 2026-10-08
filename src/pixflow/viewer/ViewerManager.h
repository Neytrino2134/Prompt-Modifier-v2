#pragma once

#include <QObject>
#include <vector>
#include <memory>
#include "MiniImageViewer.h"

namespace QuickCanvas {

class ViewerManager : public QObject {
    Q_OBJECT

public:
    static ViewerManager& instance();

    MiniImageViewer* openViewer(const QImage& image, const QString& title = "Viewer");
    void closeAll();

signals:
    void openInEditorRequested(const QImage& image);

private:
    ViewerManager() = default;
    ~ViewerManager() override = default;

    std::vector<std::unique_ptr<MiniImageViewer>> m_viewers;
};

} // namespace QuickCanvas
