#pragma once
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QImage>
#include <QTimer>
#include <QWidget>

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QResizeEvent;
namespace ModelViewer { class GlbViewport; }

namespace MeshFlow::Ui {
class SourceAssetPreview final : public QWidget {
public:
    explicit SourceAssetPreview(QWidget* parent = nullptr);
    void setPackRoot(const QString& root);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    struct Folder { QString path, label; };
    struct Inventory { QString root; QList<Folder> folders; };
    struct Pictures { QString folder; QStringList paths, models; QList<QImage> thumbnails; };
    struct ImageResult { QString path; QImage image; };
    void scan();
    void selectFolder();
    void loadFolder();
    void selectImage();
    void placeImage();
    void showModel(bool reload = false);

    QString m_pack, m_folder, m_imagePath;
    QStringList m_paths, m_models;
    QImage m_picture;
    QLabel *m_source{}, *m_image{}, *m_caption{};
    QListWidget *m_folders{}, *m_thumbnails{};
    QPushButton* m_openFolder{};
    QComboBox* m_modelChoice{};
    ModelViewer::GlbViewport* m_viewport{};
    QFileSystemWatcher m_files;
    QTimer m_refresh;
    QFutureWatcher<Inventory> m_scan;
    QFutureWatcher<Pictures> m_folderLoad;
    QFutureWatcher<ImageResult> m_imageLoad;
    bool m_scanAgain{false}, m_loadAgain{false}, m_imageAgain{false};
};
}
