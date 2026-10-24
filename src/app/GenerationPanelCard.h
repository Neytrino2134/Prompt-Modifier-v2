#pragma once
#include "UiDesign.h"
#include "services/GenerationQueue.h"
#include "services/PreviewImageCache.h"
#include <QClipboard>
#include <QApplication>
#include <QDateTime>
#include <QPainter>
#include <QTextEdit>
#include <QTimer>
#include <QMouseEvent>
#include <QBoxLayout>
#include <QVBoxLayout>
#include <functional>
namespace UI {
class GenerationCardPreview final:public QWidget {
public:
    GenerationCardPreview(const QString& path,bool loading,std::function<void()> open,QWidget* parent)
        :QWidget(parent),m_loading(loading),m_open(std::move(open)) {
        setMinimumSize(88,88);setCursor(path.isEmpty()?Qt::ArrowCursor:Qt::PointingHandCursor);
        if(!path.isEmpty())m_image=Services::PreviewImageCache::instance().get(path,384);
        m_timer.setInterval(40);connect(&m_timer,&QTimer::timeout,this,qOverload<>(&QWidget::update));
    }
protected:
    void showEvent(QShowEvent* event)override{QWidget::showEvent(event);if(m_loading)m_timer.start();}
    void hideEvent(QHideEvent* event)override{m_timer.stop();QWidget::hideEvent(event);}
    void mouseDoubleClickEvent(QMouseEvent* event)override{if(event->button()==Qt::LeftButton&&m_open)m_open();}
    void paintEvent(QPaintEvent*)override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setPen(QPen(QColor("#304962"),1));
        p.setBrush(QColor("#0c1725"));p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),6,6);
        if(!m_image.isNull()) {
            const auto size=m_image.size().scaled(this->size()-QSize(12,12),Qt::KeepAspectRatio);
            p.drawImage(QRect(QPoint((width()-size.width())/2,(height()-size.height())/2),size),m_image);
        } else if(m_loading) {
            p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor("#38bdf8"),3,Qt::SolidLine,Qt::RoundCap));
            p.drawArc(QRectF(width()/2.-13,height()/2.-13,26,26),-int(QDateTime::currentMSecsSinceEpoch()%1200)*360*16/1200,250*16);
        } else {p.setPen(QColor("#647b96"));p.drawText(rect(),Qt::AlignCenter,QString::fromUtf8("Нет превью"));}
    }
private:
    QImage m_image;bool m_loading;std::function<void()> m_open;QTimer m_timer;
};
inline QWidget* generationPanelCard(const Services::GenerationTask& task,bool history,
                                   const QString& imagePath,std::function<void()> open,QWidget* parent) {
    auto* card=new QWidget(parent);auto* row=new QBoxLayout(history?QBoxLayout::TopToBottom:QBoxLayout::LeftToRight,card);
    row->setContentsMargins(4,4,4,4);row->setSpacing(8);
    auto* picture=new QWidget(card);auto* pictureLayout=new QVBoxLayout(picture);pictureLayout->setContentsMargins(0,0,0,0);pictureLayout->setSpacing(4);
    const bool running=task.state==Services::TaskState::Running||task.state==Services::TaskState::Cancelling;
    auto* preview=new GenerationCardPreview(imagePath,running,std::move(open),picture);
    preview->setFixedHeight(history?180:96);pictureLayout->addWidget(preview);
    auto* copyImage=new QPushButton(picture);Design::iconButton(copyImage,IconType::Copy,24);
    copyImage->setToolTip("Copy image");copyImage->setEnabled(!imagePath.isEmpty());
    QObject::connect(copyImage,&QPushButton::clicked,card,[imagePath]{const QImage image(imagePath);if(!image.isNull())QApplication::clipboard()->setImage(image);});
    pictureLayout->addWidget(copyImage,0,Qt::AlignRight);if(!history)picture->setFixedWidth(100);
    auto* text=new QFrame(card);text->setStyleSheet("QFrame {background:#101d2e;border:1px solid #304962;border-radius:6px;}");
    auto* content=new QVBoxLayout(text);content->setContentsMargins(8,8,8,8);content->setSpacing(5);
    auto* headingRow=new QHBoxLayout;const auto date=(task.finished.isValid()?task.finished:task.created).toLocalTime();
    auto* heading=new QLabel(date.toString("dd.MM.yyyy HH:mm:ss")+"  ·  "+task.model,text);
    heading->setWordWrap(true);heading->setAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    heading->setStyleSheet("background:transparent;border:0;color:#b4cce5;font-weight:600;");headingRow->addWidget(heading,1);
    auto* copyPrompt=new QPushButton(text);Design::iconButton(copyPrompt,IconType::Copy,24);copyPrompt->setToolTip("Copy prompt");
    QObject::connect(copyPrompt,&QPushButton::clicked,card,[prompt=task.prompt]{QApplication::clipboard()->setText(prompt);});headingRow->addWidget(copyPrompt);content->addLayout(headingRow);
    if(!history){auto* state=new QLabel(Services::GenerationQueue::stateName(task.state)+(task.error.isEmpty()?QString():" · "+task.error),text);state->setWordWrap(true);state->setStyleSheet("background:transparent;border:0;color:#7eacd4;");content->addWidget(state);}
    auto* prompt=new QTextEdit(text);prompt->setReadOnly(true);prompt->setPlainText(task.prompt);prompt->setAlignment(Qt::AlignLeft);
    prompt->setFixedHeight(history?86:72);prompt->setFrameShape(QFrame::NoFrame);prompt->setStyleSheet("background:transparent;border:0;color:#d6e4f5;");content->addWidget(prompt);
    if(history){row->addWidget(text);row->addWidget(picture);}else{row->addWidget(picture);row->addWidget(text,1);}
    return card;
}
}
