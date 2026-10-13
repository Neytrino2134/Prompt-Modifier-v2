#pragma once
#include <QWidget>
#include <QPainter>
#include <QTimer>
#include <QElapsedTimer>
#include <QScreen>
#include <QGuiApplication>

namespace UI {
class StartupSplash final : public QWidget {
public:
    StartupSplash() : QWidget(nullptr,Qt::FramelessWindowHint|Qt::SplashScreen) {
        setAttribute(Qt::WA_TranslucentBackground);
        setFixedSize(580,320);
        if(auto* screen=QGuiApplication::primaryScreen())
            move(screen->availableGeometry().center()-rect().center());
        m_clock.start();
        auto* timer=new QTimer(this);timer->setInterval(16);
        connect(timer,&QTimer::timeout,this,qOverload<>(&QWidget::update));timer->start();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        const QRectF card=QRectF(rect()).adjusted(1,1,-1,-1);
        QLinearGradient background(0,0,width(),height());
        background.setColorAt(0,QColor("#152c46"));background.setColorAt(1,QColor("#080f1c"));
        p.setPen(QPen(QColor("#325473"),1));p.setBrush(background);p.drawRoundedRect(card,22,22);
        QFont font("Segoe UI");font.setPixelSize(13);font.setLetterSpacing(QFont::AbsoluteSpacing,4);
        p.setFont(font);p.setPen(QColor("#68d8ff"));p.drawText(QRect(40,65,500,28),Qt::AlignCenter,"CREATIVE WORKSPACE");
        font.setPixelSize(32);font.setLetterSpacing(QFont::AbsoluteSpacing,0);font.setWeight(QFont::DemiBold);
        p.setFont(font);p.setPen(QColor("#edf6ff"));p.drawText(QRect(30,108,520,50),Qt::AlignCenter,"Prompt Modifier 2");
        font.setPixelSize(13);font.setWeight(QFont::Normal);p.setFont(font);p.setPen(QColor("#91acc7"));
        p.drawText(QRect(40,167,500,28),Qt::AlignCenter,QString::fromUtf8("Подготовка рабочего пространства…"));
        const QRectF track(100,231,380,4);p.setPen(Qt::NoPen);p.setBrush(QColor("#20364c"));p.drawRoundedRect(track,2,2);
        p.save();p.setClipRect(track);
        const qreal phase=(m_clock.elapsed()%1600)/1600.0;
        QLinearGradient glow(100+phase*500-120,0,100+phase*500,0);
        glow.setColorAt(0,QColor(0,190,255,0));glow.setColorAt(.5,QColor("#54d9ff"));glow.setColorAt(1,QColor(160,120,255,0));
        p.fillRect(QRectF(100+phase*500-120,231,120,4),glow);p.restore();
    }
private:
    QElapsedTimer m_clock;
};
}
