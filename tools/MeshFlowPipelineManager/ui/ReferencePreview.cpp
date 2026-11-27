#include "ReferencePreview.h"
#include "Widgets.h"
#include "modules/Projects/PackInspector.h"
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QListWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
constexpr int CoverHeight=360;
constexpr int Thumb=64;
constexpr int Cell=Thumb+8;      // three columns beside the large picture
constexpr int PerTick=6;          // thumbnails decoded between two UI events
constexpr int RereadMs=4000;      // the same pack is not walked more often
// Decodes no more pixels than the preview shows.
QPixmap load(const QString& path,const QSize& bounds) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize size=reader.size();
    if(size.isValid() && (size.width()>bounds.width() || size.height()>bounds.height()))
        reader.setScaledSize(size.scaled(bounds,Qt::KeepAspectRatio));
    return QPixmap::fromImage(reader.read());
}
}

ReferencePreview::ReferencePreview(QWidget* parent):QGroupBox("Reference",parent) {
    auto* layout=new QVBoxLayout(this);
    layout->setSpacing(8);
    auto* row=new QHBoxLayout;
    row->setSpacing(10);
    m_cover=new QLabel(this);
    m_cover->setAlignment(Qt::AlignCenter);
    m_cover->setFixedHeight(CoverHeight);
    m_cover->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    m_cover->setCursor(Qt::PointingHandCursor);
    m_cover->setWordWrap(true);
    m_cover->installEventFilter(this);
    row->addWidget(m_cover,3);
    m_grid=new QListWidget(this);
    m_grid->setViewMode(QListView::IconMode);
    m_grid->setResizeMode(QListView::Adjust);
    m_grid->setMovement(QListView::Static);
    m_grid->setIconSize({Thumb,Thumb});
    m_grid->setGridSize({Cell,Cell});
    m_grid->setSpacing(0);
    m_grid->setStyleSheet("QListWidget::item{padding:0;margin:0;}");
    m_grid->setMinimumWidth(Cell*3+22);
    m_grid->setUniformItemSizes(true);
    m_grid->setFixedHeight(CoverHeight);
    m_grid->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_grid->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    row->addWidget(m_grid,2);
    layout->addLayout(row);
    m_caption=makeMutedLabel({},this);
    layout->addWidget(m_caption);
    m_loader=new QTimer(this);
    m_loader->setInterval(0);
    connect(m_loader,&QTimer::timeout,this,&ReferencePreview::loadThumbnails);
    connect(m_grid,&QListWidget::currentRowChanged,this,&ReferencePreview::select);
    connect(m_grid,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* item){open(m_grid->row(item));});
    showPack({});
}

void ReferencePreview::showPack(const QString& root) {
    if(root==m_root && m_read.isValid() && m_read.elapsed()<RereadMs)return;
    m_root=root;
    m_read.start();
    const bool chosen=!root.trimmed().isEmpty();
    QStringList images=chosen?Projects::referenceImages(root):QStringList();
    const int references=int(images.size());
    if(chosen)images<<Projects::sourceImages(root);
    QString signature=root;
    for(const auto& path:std::as_const(images))
        signature+=QStringLiteral("|%1@%2").arg(path).arg(QFileInfo(path).lastModified().toMSecsSinceEpoch());
    if(signature==m_signature)return;
    m_signature=signature;
    m_images=images;
    m_references=references;
    m_index=-1;
    m_loaded=0;
    m_picture={};
    m_grid->clear();
    QPixmap blank(Thumb,Thumb);
    blank.fill(QColor(255,255,255,12));
    for(int i=0;i<m_images.size();++i) {
        auto* item=new QListWidgetItem(QIcon(blank),QString(),m_grid);
        item->setToolTip(QStringLiteral("%1\n%2").arg(i<m_references?QStringLiteral("Reference"):QStringLiteral("Source"),
                                                      QDir(root).relativeFilePath(m_images.at(i))));
    }
    m_grid->setVisible(m_images.size()>1);
    if(m_images.isEmpty()) {
        m_loader->stop();
        m_cover->setPixmap({});
        m_cover->setText(!chosen?QStringLiteral("Choose a pack folder")
                                :QStringLiteral("No pictures: put <pack>_REF_01.png at the pack root"));
        m_caption->clear();
        return;
    }
    m_loader->start();
    m_grid->setCurrentRow(0);
    select(0);
}

void ReferencePreview::loadThumbnails() {
    for(int n=0;n<PerTick && m_loaded<m_images.size() && m_loaded<m_grid->count();++n,++m_loaded) {
        const auto picture=load(m_images.at(m_loaded),{Thumb*2,Thumb*2});
        if(!picture.isNull())m_grid->item(m_loaded)->setIcon(QIcon(picture));
    }
    if(m_loaded>=m_images.size())m_loader->stop();
}

void ReferencePreview::select(int index) {
    if(index<0 || index>=m_images.size() || index==m_index)return;
    m_index=index;
    const QString path=m_images.at(index);
    m_picture=load(path,{1400,CoverHeight*2});
    const QString count=m_references?QStringLiteral("%1 reference(s), %2 source picture(s)").arg(m_references).arg(m_images.size()-m_references)
                                    :QStringLiteral("no reference, %1 source picture(s)").arg(m_images.size());
    m_caption->setText(QStringLiteral("%1  ·  %2").arg(QDir::toNativeSeparators(QDir(m_root).relativeFilePath(path)),count));
    m_cover->setToolTip(QStringLiteral("Double click to open %1").arg(QDir::toNativeSeparators(path)));
    fit();
}

void ReferencePreview::fit() {
    if(m_index<0)return;
    if(m_picture.isNull()) {
        m_cover->setPixmap({});
        m_cover->setText(QStringLiteral("This image cannot be read"));
        return;
    }
    const qreal ratio=devicePixelRatioF();
    auto scaled=m_picture.scaled(QSize(qMax(1,m_cover->width()),CoverHeight)*ratio,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    scaled.setDevicePixelRatio(ratio);
    m_cover->setPixmap(scaled);
}

void ReferencePreview::open(int index) {
    if(index>=0 && index<m_images.size())QDesktopServices::openUrl(QUrl::fromLocalFile(m_images.at(index)));
}

void ReferencePreview::resizeEvent(QResizeEvent* event) {
    QGroupBox::resizeEvent(event);
    layout()->activate();
    fit();
}

bool ReferencePreview::eventFilter(QObject* watched,QEvent* event) {
    if(watched==m_cover && event->type()==QEvent::MouseButtonDblClick && m_index>=0) {
        open(m_index);
        return true;
    }
    return QGroupBox::eventFilter(watched,event);
}
}
