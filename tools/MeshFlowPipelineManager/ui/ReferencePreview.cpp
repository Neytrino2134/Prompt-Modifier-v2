#include "ReferencePreview.h"
#include "Widgets.h"
#include "modules/Projects/PackInspector.h"
#include <QDateTime>
#include <QDesktopServices>
#include <QEvent>
#include <QFileInfo>
#include <QImageReader>
#include <QLabel>
#include <QListWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
constexpr int CoverHeight=260;
constexpr int Thumb=64;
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
    m_cover=new QLabel(this);
    m_cover->setAlignment(Qt::AlignCenter);
    m_cover->setFixedHeight(CoverHeight);
    m_cover->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    m_cover->setCursor(Qt::PointingHandCursor);
    m_cover->installEventFilter(this);
    layout->addWidget(m_cover);
    m_strip=new QListWidget(this);
    m_strip->setViewMode(QListView::IconMode);
    m_strip->setFlow(QListView::LeftToRight);
    m_strip->setWrapping(false);
    m_strip->setMovement(QListView::Static);
    m_strip->setIconSize({Thumb,Thumb});
    m_strip->setFixedHeight(Thumb+28);
    m_strip->setSpacing(4);
    m_strip->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    layout->addWidget(m_strip);
    m_caption=makeMutedLabel({},this);
    layout->addWidget(m_caption);
    connect(m_strip,&QListWidget::currentRowChanged,this,&ReferencePreview::select);
    showPack({});
}

void ReferencePreview::showPack(const QString& root) {
    const QStringList images=root.trimmed().isEmpty()?QStringList():Projects::referenceImages(root);
    QString signature=root;
    for(const auto& path:images)signature+=QStringLiteral("|%1@%2").arg(path).arg(QFileInfo(path).lastModified().toMSecsSinceEpoch());
    if(signature==m_signature)return;
    m_signature=signature;
    m_images=images;
    m_index=-1;
    m_picture={};
    m_strip->clear();
    for(const auto& path:m_images) {
        auto* item=new QListWidgetItem(QIcon(load(path,{Thumb*2,Thumb*2})),QString(),m_strip);
        item->setToolTip(QFileInfo(path).fileName());
        item->setSizeHint({Thumb+8,Thumb+8});
    }
    m_strip->setVisible(m_images.size()>1);
    if(m_images.isEmpty()) {
        m_cover->setPixmap({});
        m_cover->setText(root.trimmed().isEmpty()?QStringLiteral("Choose a pack folder")
                                                  :QStringLiteral("No reference images (<pack>_REF_01.png at the pack root)"));
        m_caption->clear();
        return;
    }
    m_strip->setCurrentRow(0);
    select(0);
}

void ReferencePreview::select(int index) {
    if(index<0 || index>=m_images.size() || index==m_index)return;
    m_index=index;
    const QString path=m_images.at(index);
    m_picture=load(path,{1400,CoverHeight*2});
    m_caption->setText(QStringLiteral("%1  ·  %2 of %3").arg(QFileInfo(path).fileName()).arg(index+1).arg(m_images.size()));
    m_cover->setToolTip(QStringLiteral("Double click to open %1").arg(path));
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

void ReferencePreview::resizeEvent(QResizeEvent* event) {
    QGroupBox::resizeEvent(event);
    layout()->activate();
    fit();
}

bool ReferencePreview::eventFilter(QObject* watched,QEvent* event) {
    if(watched==m_cover && event->type()==QEvent::MouseButtonDblClick && m_index>=0) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_images.at(m_index)));
        return true;
    }
    return QGroupBox::eventFilter(watched,event);
}
}
