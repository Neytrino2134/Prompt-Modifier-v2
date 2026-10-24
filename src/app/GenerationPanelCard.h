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
    const bool running=task.state==Services::TaskState::Running||task.state==Services::TaskState::Cancelling;
    if(history){
        auto* card=new QWidget(parent);
        auto* col=new QVBoxLayout(card);
        col->setContentsMargins(4,4,4,4);col->setSpacing(8);

        auto* picture=new QWidget(card);
        auto* pictureLayout=new QVBoxLayout(picture);
        pictureLayout->setContentsMargins(0,0,0,0);pictureLayout->setSpacing(4);
        auto* preview=new GenerationCardPreview(imagePath,running,std::move(open),picture);
        preview->setFixedHeight(180);
        auto* copyImage=new QPushButton(preview);
        Design::iconButton(copyImage,IconType::Copy,24);
        copyImage->setToolTip("Copy image");copyImage->setEnabled(!imagePath.isEmpty());
        copyImage->setStyleSheet("QPushButton {background:rgba(12,23,37,0.78);border:1px solid #304962;border-radius:4px;}"
                                "QPushButton:hover {background:#1b324c;border-color:#466b8f;}");
        auto* copyRow=new QHBoxLayout(preview);
        copyRow->setContentsMargins(6,6,6,6);copyRow->addStretch();copyRow->addWidget(copyImage,0,Qt::AlignTop);
        QObject::connect(copyImage,&QPushButton::clicked,card,[imagePath]{const QImage image(imagePath);if(!image.isNull())QApplication::clipboard()->setImage(image);});
        pictureLayout->addWidget(preview);

        auto* text=new QFrame(card);
        text->setStyleSheet("QFrame {background:#101d2e;border:1px solid #304962;border-radius:6px;}");
        auto* content=new QVBoxLayout(text);
        content->setContentsMargins(8,8,8,8);content->setSpacing(5);
        auto* headingRow=new QHBoxLayout;
        const auto date=(task.finished.isValid()?task.finished:task.created).toLocalTime();
        auto* heading=new QLabel(date.toString("dd.MM.yyyy HH:mm:ss")+"  ·  "+task.model,text);
        heading->setWordWrap(true);heading->setAlignment(Qt::AlignLeft|Qt::AlignVCenter);
        heading->setStyleSheet("background:transparent;border:0;color:#b4cce5;font-weight:600;");
        headingRow->addWidget(heading,1);
        auto* copyPrompt=new QPushButton(text);
        Design::iconButton(copyPrompt,IconType::Copy,24);
        copyPrompt->setToolTip("Copy prompt");
        QObject::connect(copyPrompt,&QPushButton::clicked,card,[prompt=task.prompt]{QApplication::clipboard()->setText(prompt);});
        headingRow->addWidget(copyPrompt);
        content->addLayout(headingRow);

        auto* prompt=new QTextEdit(text);
        prompt->setReadOnly(true);prompt->setPlainText(task.prompt);prompt->setAlignment(Qt::AlignLeft);
        prompt->setFixedHeight(86);prompt->setFrameShape(QFrame::NoFrame);
        prompt->setStyleSheet("background:transparent;border:0;color:#d6e4f5;");
        content->addWidget(prompt);

        col->addWidget(picture);
        col->addWidget(text);
        return card;
    }

    auto* card=new QWidget(parent);
    auto* outer=new QVBoxLayout(card);
    outer->setContentsMargins(4,4,4,4);outer->setSpacing(0);

    auto* frame=new QFrame(card);
    frame->setStyleSheet("QFrame {background:#101d2e;border:1px solid #304962;border-radius:6px;}");
    auto* content=new QVBoxLayout(frame);
    content->setContentsMargins(8,8,8,8);content->setSpacing(6);

    auto* headingRow=new QHBoxLayout;
    const auto date=(task.finished.isValid()?task.finished:task.created).toLocalTime();
    auto* heading=new QLabel(date.toString("dd.MM.yyyy HH:mm:ss")+"  ·  "+task.model,frame);
    heading->setWordWrap(true);heading->setAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    heading->setStyleSheet("background:transparent;border:0;color:#b4cce5;font-weight:600;");
    headingRow->addWidget(heading,1);
    auto* copyPrompt=new QPushButton(frame);
    Design::iconButton(copyPrompt,IconType::Copy,24);
    copyPrompt->setToolTip("Copy prompt");
    QObject::connect(copyPrompt,&QPushButton::clicked,card,[prompt=task.prompt]{QApplication::clipboard()->setText(prompt);});
    headingRow->addWidget(copyPrompt);
    content->addLayout(headingRow);

    auto* state=new QLabel(Services::GenerationQueue::stateName(task.state)+(task.error.isEmpty()?QString():" · "+task.error),frame);
    state->setWordWrap(true);state->setStyleSheet("background:transparent;border:0;color:#7eacd4;");
    content->addWidget(state);

    auto* bodyRow=new QHBoxLayout;
    bodyRow->setContentsMargins(0,0,0,0);bodyRow->setSpacing(8);

    auto* preview=new GenerationCardPreview(imagePath,running,std::move(open),frame);
    preview->setFixedSize(96,96);
    auto* copyImage=new QPushButton(preview);
    Design::iconButton(copyImage,IconType::Copy,20);
    copyImage->setToolTip("Copy image");copyImage->setEnabled(!imagePath.isEmpty());
    copyImage->setStyleSheet("QPushButton {background:rgba(12,23,37,0.78);border:1px solid #304962;border-radius:4px;}"
                            "QPushButton:hover {background:#1b324c;border-color:#466b8f;}");
    auto* copyRow=new QHBoxLayout(preview);
    copyRow->setContentsMargins(4,4,4,4);copyRow->addStretch();copyRow->addWidget(copyImage,0,Qt::AlignTop);
    QObject::connect(copyImage,&QPushButton::clicked,card,[imagePath]{const QImage image(imagePath);if(!image.isNull())QApplication::clipboard()->setImage(image);});
    bodyRow->addWidget(preview,0,Qt::AlignTop);

    auto* prompt=new QTextEdit(frame);
    prompt->setReadOnly(true);prompt->setPlainText(task.prompt);prompt->setAlignment(Qt::AlignLeft);
    prompt->setFixedHeight(96);prompt->setFrameShape(QFrame::NoFrame);
    prompt->setStyleSheet("background:transparent;border:0;color:#d6e4f5;");
    bodyRow->addWidget(prompt,1);

    content->addLayout(bodyRow);
    outer->addWidget(frame);
    return card;
}
}
