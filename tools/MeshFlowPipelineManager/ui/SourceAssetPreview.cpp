#include "SourceAssetPreview.h"
#include "modelviewer/GlbViewport.h"
#include <QBoxLayout>
#include <QCollator>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGroupBox>
#include <QImageReader>
#include <QLabel>
#include <QListWidget>
#include <QPromise>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSplitter>
#include <QThreadPool>
#include <algorithm>

namespace MeshFlow::Ui {
namespace {
template<typename T, typename Work>
void run(QFutureWatcher<T>& watcher, Work work) {
    QPromise<T> promise;
    watcher.setFuture(promise.future());
    QThreadPool::globalInstance()->start([promise=std::move(promise),work=std::move(work)]() mutable {
        promise.start();
        promise.addResult(work());
        promise.finish();
    });
}

QCollator naturalOrder() {
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    return collator;
}

QImage readPreview(const QString& path, QSize bounds) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const auto source = reader.size();
    if (!source.isValid() || qint64(source.width()) * source.height() > 128LL * 1024 * 1024) return {};
    if (source.width() > bounds.width() || source.height() > bounds.height())
        reader.setScaledSize(source.scaled(bounds,Qt::KeepAspectRatio));
    return reader.read();
}

bool isConcept(const QString& filename) {
    static const QRegularExpression conceptName(
        QStringLiteral("(concept|концепт|(^|[_ .-])ref(?:erence)?[0-9]*($|[_ .-]))"),
        QRegularExpression::CaseInsensitiveOption);
    return conceptName.match(filename).hasMatch();
}
}

SourceAssetPreview::SourceAssetPreview(QWidget* parent) : QWidget(parent) {
    setObjectName("sourceAssetPreview");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16,12,16,16);
    auto* header = new QHBoxLayout;
    m_source = new QLabel(tr("Choose a pack in Blender Processing."), this);
    m_source->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto* refresh = new QPushButton(tr("Refresh"), this);
    m_openFolder = new QPushButton(tr("Open asset folder"), this);
    m_openFolder->setEnabled(false);
    header->addWidget(m_source,1);
    header->addWidget(refresh);
    header->addWidget(m_openFolder);
    layout->addLayout(header);

    auto* split = new QSplitter(this);
    m_folders = new QListWidget(split);
    m_folders->setObjectName("sourceAssetFolders");
    m_folders->setUniformItemSizes(true);
    m_folders->setMinimumWidth(165);
    split->addWidget(m_folders);

    auto* imagePanel = new QGroupBox(tr("Images and concept"), split);
    auto* imageLayout = new QVBoxLayout(imagePanel);
    m_image = new QLabel(tr("Select an asset folder"), imagePanel);
    m_image->setAlignment(Qt::AlignCenter);
    m_image->setMinimumSize(180,160);
    m_image->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    m_image->setObjectName("sourceAssetImage");
    m_caption = new QLabel(imagePanel);
    m_caption->setWordWrap(true);
    m_caption->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_thumbnails = new QListWidget(imagePanel);
    m_thumbnails->setObjectName("sourceAssetImages");
    m_thumbnails->setViewMode(QListView::IconMode);
    m_thumbnails->setFlow(QListView::LeftToRight);
    m_thumbnails->setWrapping(false);
    m_thumbnails->setMovement(QListView::Static);
    m_thumbnails->setIconSize({74,64});
    m_thumbnails->setGridSize({86,86});
    m_thumbnails->setFixedHeight(112);
    m_thumbnails->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    imageLayout->addWidget(m_image,1);
    imageLayout->addWidget(m_caption);
    imageLayout->addWidget(m_thumbnails);
    split->addWidget(imagePanel);

    auto* modelPanel = new QGroupBox(tr("GLB model"), split);
    auto* modelLayout = new QVBoxLayout(modelPanel);
    m_modelChoice = new QComboBox(modelPanel);
    m_modelChoice->setVisible(false);
    m_viewport = new ModelViewer::GlbViewport(modelPanel);
    modelLayout->addWidget(m_modelChoice);
    modelLayout->addWidget(m_viewport,1);
    split->addWidget(modelPanel);
    split->setStretchFactor(1,1);
    split->setStretchFactor(2,1);
    split->setSizes({210,510,510});
    layout->addWidget(split,1);

    m_refresh.setInterval(250);
    m_refresh.setSingleShot(true);
    connect(&m_refresh,&QTimer::timeout,this,&SourceAssetPreview::scan);
    connect(&m_files,&QFileSystemWatcher::directoryChanged,this,[this] { m_refresh.start(); });
    connect(&m_files,&QFileSystemWatcher::fileChanged,this,[this] { m_refresh.start(); });
    connect(refresh,&QPushButton::clicked,this,&SourceAssetPreview::scan);
    connect(m_openFolder,&QPushButton::clicked,this,[this] {
        if (!m_folder.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(m_folder));
    });
    connect(m_folders,&QListWidget::currentRowChanged,this,[this] { selectFolder(); });
    connect(m_thumbnails,&QListWidget::currentRowChanged,this,[this] { selectImage(); });
    connect(m_thumbnails,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* item) {
        const int row = m_thumbnails->row(item);
        if (row >= 0 && row < m_paths.size()) QDesktopServices::openUrl(QUrl::fromLocalFile(m_paths[row]));
    });
    connect(m_modelChoice,&QComboBox::currentIndexChanged,this,[this] { showModel(); });
    connect(&m_scan,&QFutureWatcher<Inventory>::finished,this,[this] {
        const auto result=m_scan.result();
        if (result.root == m_pack) {
            const auto before = m_folder;
            int selected = 0;
            const QSignalBlocker lock(m_folders);
            m_folders->clear();
            for (const auto& folder : result.folders) {
                auto* item = new QListWidgetItem(folder.label,m_folders);
                item->setData(Qt::UserRole,folder.path);
                item->setToolTip(QDir::toNativeSeparators(folder.path));
                if (folder.path == before) selected = m_folders->count()-1;
            }
            if (m_folders->count()) m_folders->setCurrentRow(selected);
            else if (!m_pack.isEmpty()) m_source->setText(tr("No asset folders in !SourceFiles"));
            selectFolder();
        }
        if (std::exchange(m_scanAgain,false)) scan();
    });
    connect(&m_folderLoad,&QFutureWatcher<Pictures>::finished,this,[this] {
        const auto result=m_folderLoad.result();
        if (result.folder == m_folder) {
            m_paths=result.paths;
            m_models=result.models;
            const auto watched = m_files.files();
            if (!watched.isEmpty()) m_files.removePaths(watched);
            const auto localFiles = m_paths + m_models;
            if (!localFiles.isEmpty()) m_files.addPaths(localFiles);
            const auto previous=m_imagePath;
            {
                const QSignalBlocker thumbnails(m_thumbnails), models(m_modelChoice);
                const auto oldModel=m_modelChoice->currentData().toString();
                m_thumbnails->clear();
                m_modelChoice->clear();
                for (int i=0; i<m_paths.size(); ++i) {
                    const auto name=QFileInfo(m_paths[i]).fileName();
                    auto* item=new QListWidgetItem(QIcon(QPixmap::fromImage(result.thumbnails[i])),
                                                   isConcept(name) ? tr("Concept") : QString::number(i+1),m_thumbnails);
                    item->setToolTip(name);
                }
                for (const auto& path:m_models) m_modelChoice->addItem(QFileInfo(path).fileName(),path);
                m_modelChoice->setCurrentIndex(qMax(0,m_modelChoice->findData(oldModel)));
                m_modelChoice->setVisible(m_models.size()>1);
                if (!m_paths.isEmpty()) m_thumbnails->setCurrentRow(qMax<qsizetype>(0,m_paths.indexOf(previous)));
            }
            selectImage();
            showModel(true);
        }
        if (std::exchange(m_loadAgain,false)) loadFolder();
    });
    connect(&m_imageLoad,&QFutureWatcher<ImageResult>::finished,this,[this] {
        const auto result=m_imageLoad.result();
        if (result.path == m_imagePath) {
            m_picture=result.image;
            placeImage();
        }
        if (std::exchange(m_imageAgain,false)) selectImage();
    });
}

void SourceAssetPreview::setPackRoot(const QString& root) {
    if (root == m_pack) return;
    m_pack=root;
    m_folders->clear();
    selectFolder();
    m_source->setText(root.isEmpty()?tr("Choose a pack in Blender Processing."):QDir::toNativeSeparators(root));
    scan();
}

void SourceAssetPreview::scan() {
    if (m_scan.isRunning()) { m_scanAgain=true; return; }
    const auto pack=m_pack;
    run(m_scan,[pack] {
        Inventory result;
        result.root=pack;
        if (pack.isEmpty()) return result;
        QDir root(pack);
        if (!QStringList{"!SourceFiles","Source Files","SourceFiles"}.contains(root.dirName(),Qt::CaseInsensitive)) {
            for (const auto& name : {"!SourceFiles","Source Files","SourceFiles"}) {
                if (root.cd(name)) break;
            }
            if (root.absolutePath()==QDir(pack).absolutePath()) return result;
        }
        auto order=naturalOrder();
        QStringList pending{root.absolutePath()};
        while (!pending.isEmpty()) {
            const QDir dir(pending.takeLast());
            auto folders=dir.entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks);
            std::sort(folders.begin(),folders.end(),[&](const auto& a,const auto& b) {
                return order.compare(a.fileName(),b.fileName())>0;
            });
            for (const auto& folder:folders)
                if (!folder.isJunction()) pending << folder.absoluteFilePath();
            if (dir.absolutePath()!=root.absolutePath() ||
                !dir.entryList({"*.glb","*.png","*.jpg","*.jpeg","*.webp"},QDir::Files).isEmpty())
                result.folders.append({dir.absolutePath(),root.relativeFilePath(dir.absolutePath())});
        }
        return result;
    });
}

void SourceAssetPreview::selectFolder() {
    const auto path=m_folders->currentItem()?m_folders->currentItem()->data(Qt::UserRole).toString():QString{};
    if (path!=m_folder) {
        m_folder=path;
        const auto watched = m_files.files();
        if (!watched.isEmpty()) m_files.removePaths(watched);
        m_paths.clear();m_models.clear();m_imagePath.clear();m_picture={};
        m_thumbnails->clear();
        m_modelChoice->clear();
        m_modelChoice->hide();
        m_viewport->setSource({});
        m_caption->clear();
        m_image->setPixmap({});
        m_image->setText(path.isEmpty()?tr("Select an asset folder"):tr("Loading previews…"));
    }
    m_openFolder->setEnabled(!m_folder.isEmpty());
    const auto watched=m_files.directories();
    if (!watched.isEmpty()) m_files.removePaths(watched);
    if (!m_pack.isEmpty() && QFileInfo(m_pack).isDir()) m_files.addPath(m_pack);
    const QDir pack(m_pack);
    for (const auto& name:{"!SourceFiles","Source Files","SourceFiles"})
        if (!m_pack.isEmpty() && QFileInfo(pack.filePath(name)).isDir()) m_files.addPath(pack.filePath(name));
    if (!path.isEmpty() && !m_files.directories().contains(path)) m_files.addPath(path);
    if (!path.isEmpty()) loadFolder();
}

void SourceAssetPreview::loadFolder() {
    if (m_folderLoad.isRunning()) { m_loadAgain=true; return; }
    if (m_folder.isEmpty()) return;
    run(m_folderLoad,[folder=m_folder] {
        Pictures result;
        result.folder=folder;
        const QDir dir(folder);
        const auto order=naturalOrder();
        auto files=dir.entryInfoList({"*.glb","*.png","*.jpg","*.jpeg","*.webp","*.bmp","*.tif","*.tiff"},QDir::Files|QDir::NoSymLinks);
        std::sort(files.begin(),files.end(),[&](const auto& a,const auto& b) {
            const bool aConcept=isConcept(a.completeBaseName()), bConcept=isConcept(b.completeBaseName());
            return aConcept!=bConcept ? aConcept : order.compare(a.fileName(),b.fileName())<0;
        });
        for (const auto& file:files) {
            if (file.suffix().compare("glb",Qt::CaseInsensitive)==0) result.models << file.absoluteFilePath();
            else {
                result.paths << file.absoluteFilePath();
                result.thumbnails << readPreview(file.absoluteFilePath(),{148,128});
            }
        }
        return result;
    });
}

void SourceAssetPreview::selectImage() {
    const int row=m_thumbnails->currentRow();
    m_imagePath=row>=0 && row<m_paths.size() ? m_paths[row] : QString{};
    if (m_imagePath.isEmpty()) {
        m_picture={};
        m_image->setPixmap({});
        m_image->setText(m_folder.isEmpty()?tr("Select an asset folder"):tr("No images in this folder"));
        m_caption->clear();
        return;
    }
    const auto name=QFileInfo(m_imagePath).fileName();
    m_caption->setText(isConcept(name)?tr("Concept · %1").arg(name):name);
    m_image->setPixmap({});
    m_image->setText(tr("Loading image…"));
    if (m_imageLoad.isRunning()) { m_imageAgain=true; return; }
    run(m_imageLoad,[path=m_imagePath] { return ImageResult{path,readPreview(path,{1500,1200})}; });
}

void SourceAssetPreview::placeImage() {
    if (m_imagePath.isEmpty()) return;
    if (m_picture.isNull()) {
        m_image->setText(tr("Image could not be read"));
        return;
    }
    m_image->setPixmap(QPixmap::fromImage(m_picture.scaled(m_image->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation)));
}

void SourceAssetPreview::showModel(bool reload) {
    m_viewport->setSource(m_modelChoice->currentData().toString(),reload);
}

void SourceAssetPreview::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    placeImage();
}
}
