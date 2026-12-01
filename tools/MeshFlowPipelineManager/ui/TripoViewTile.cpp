#include "TripoViewTile.h"
#include <QApplication>
#include <QCache>
#include <QCheckBox>
#include <QDateTime>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QSignalBlocker>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
constexpr const char* kViewMime="application/x-meshflow-tripo-view";
QString droppedImage(const QMimeData* data) {
    for(const auto& url:data->urls()) {
        const QString path=url.toLocalFile();
        if(QStringList{"png","jpg","jpeg","webp"}.contains(QFileInfo(path).suffix().toLower()))return path;
    }
    return {};
}
}

QImage tripoPreview(const QString& path,const QSize& bounds) {
    if(path.isEmpty())return {};
    static QCache<QString,QImage> cache(96*1024);   // KiB
    const QFileInfo info(path);
    const QString key=QStringLiteral("%1|%2|%3x%4").arg(path).arg(info.lastModified().toMSecsSinceEpoch()).arg(bounds.width()).arg(bounds.height());
    if(const auto* found=cache.object(key))return *found;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize size=reader.size();
    if(!size.isValid() || qint64(size.width())*size.height()>128LL*1024*1024)return {};
    if(size.width()>bounds.width() || size.height()>bounds.height())reader.setScaledSize(size.scaled(bounds,Qt::KeepAspectRatio));
    const QImage image=reader.read();
    if(!image.isNull())cache.insert(key,new QImage(image),int(image.sizeInBytes()/1024)+1);
    return image;
}

TripoViewTile::TripoViewTile(const QString& view,const QString& group,QWidget* parent):QFrame(parent),m_view(view),m_group(group) {
    setObjectName("tripoTile");
    setAttribute(Qt::WA_StyledBackground);
    setAcceptDrops(true);
    setMinimumSize(150,170);
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(8,6,8,6);
    layout->setSpacing(4);
    auto* top=new QHBoxLayout;
    m_name=new QLabel(view.left(1).toUpper()+view.mid(1),this);
    m_name->setStyleSheet("font-weight:700;");
    top->addWidget(m_name);
    top->addStretch(1);
    m_enabled=new QCheckBox("Send",this);
    m_enabled->setToolTip("Switched-off views are not uploaded for generation");
    m_enabled->setChecked(true);
    top->addWidget(m_enabled);
    layout->addLayout(top);
    m_image=new QLabel(this);
    m_image->setAlignment(Qt::AlignCenter);
    m_image->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    m_image->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_image->setMinimumHeight(96);
    layout->addWidget(m_image,1);
    auto* bottom=new QHBoxLayout;
    m_choose=new QToolButton(this);
    m_choose->setText("Choose…");
    m_choose->setCursor(Qt::PointingHandCursor);
    bottom->addWidget(m_choose);
    bottom->addStretch(1);
    m_clear=new QToolButton(this);
    m_clear->setText("Clear");
    m_clear->setCursor(Qt::PointingHandCursor);
    bottom->addWidget(m_clear);
    layout->addLayout(bottom);
    connect(m_enabled,&QCheckBox::toggled,this,[this](bool on){paintState();emit enabledChanged(m_view,on);});
    connect(m_choose,&QToolButton::clicked,this,[this]{emit chooseRequested(m_view,m_choose->mapToGlobal(QPoint(0,m_choose->height())));});
    connect(m_clear,&QToolButton::clicked,this,[this]{emit clearRequested(m_view);});
    setImage({},true);
}

bool TripoViewTile::viewEnabled() const {return m_enabled->isChecked();}

void TripoViewTile::setImage(const QString& path,bool enabled) {
    m_path=path;
    m_picture=tripoPreview(path,{520,520});
    {
        const QSignalBlocker block(m_enabled);
        m_enabled->setChecked(enabled);
    }
    setToolTip(path.isEmpty()?QStringLiteral("Drop an image here"):QFileInfo(path).fileName());
    m_clear->setEnabled(!m_locked && !path.isEmpty());
    placePicture();
    paintState();
}

void TripoViewTile::setCurrent(bool current) {
    if(m_current==current)return;
    m_current=current;
    paintState();
}

void TripoViewTile::setLocked(bool locked) {
    m_locked=locked;
    m_enabled->setEnabled(!locked);
    m_choose->setEnabled(!locked);
    m_clear->setEnabled(!locked && !m_path.isEmpty());
    setAcceptDrops(!locked);
}

void TripoViewTile::paintState(bool target) {
    const bool on=m_enabled->isChecked();
    setStyleSheet(QStringLiteral("QFrame#tripoTile{border:2px %1 %2;border-radius:10px;background:%3;}")
        .arg(m_path.isEmpty()?"dashed":"solid",target?"#38bdf8":m_current?"#00d2ff":!on?"#4a3a22":"#25405c",on?"#0c1622":"#14110c"));
    m_image->setEnabled(on);   // a switched-off view is shown dimmed
}

void TripoViewTile::placePicture() {
    if(m_picture.isNull()) {
        m_image->setPixmap({});
        m_image->setText(m_path.isEmpty()?QStringLiteral("Empty\nDrop an image"):QStringLiteral("Cannot read the image"));
        return;
    }
    m_image->setPixmap(QPixmap::fromImage(m_picture.scaled(m_image->size().expandedTo({64,64}),Qt::KeepAspectRatio,Qt::SmoothTransformation)));
}

void TripoViewTile::resizeEvent(QResizeEvent* event) {
    QFrame::resizeEvent(event);
    layout()->activate();
    placePicture();
}

void TripoViewTile::mousePressEvent(QMouseEvent* event) {
    if(event->button()==Qt::LeftButton) {
        m_press=event->pos();
        emit clicked(m_view);
    }
    QFrame::mousePressEvent(event);
}

void TripoViewTile::mouseMoveEvent(QMouseEvent* event) {
    if(m_locked || m_path.isEmpty() || !(event->buttons()&Qt::LeftButton)
       || (event->pos()-m_press).manhattanLength()<QApplication::startDragDistance())return;
    auto* drag=new QDrag(this);
    auto* mime=new QMimeData;
    mime->setData(kViewMime,(m_group+'\n'+m_view).toUtf8());
    drag->setMimeData(mime);
    if(!m_picture.isNull())drag->setPixmap(QPixmap::fromImage(m_picture.scaled(96,96,Qt::KeepAspectRatio,Qt::SmoothTransformation)));
    drag->exec(Qt::MoveAction);
}

void TripoViewTile::dragEnterEvent(QDragEnterEvent* event) {
    const auto* mime=event->mimeData();
    const auto parts=QString::fromUtf8(mime->data(kViewMime)).split('\n');
    const bool slot=parts.size()==2 && parts.first()==m_group && parts.last()!=m_view;
    if(!slot && droppedImage(mime).isEmpty())return;
    event->acceptProposedAction();
    paintState(true);
}

void TripoViewTile::dragLeaveEvent(QDragLeaveEvent*) {paintState();}

void TripoViewTile::dropEvent(QDropEvent* event) {
    paintState();
    const auto* mime=event->mimeData();
    const auto parts=QString::fromUtf8(mime->data(kViewMime)).split('\n');
    if(parts.size()==2 && parts.first()==m_group) {
        event->acceptProposedAction();
        emit swapRequested(parts.last(),m_view);
        return;
    }
    const QString image=droppedImage(mime);
    if(image.isEmpty())return;
    event->acceptProposedAction();
    emit fileDropped(m_view,image);
}
}
