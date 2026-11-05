#pragma once
#include "services/NotificationEvents.h"
#include "services/LogService.h"
#include "NotificationPreferences.h"
#include "rendering/NotificationOverlay.h"
#include <QMouseEvent>
#include "GlassSurfaceEffect.h"
#include "ThemePalette.h"
#include <QVariantAnimation>
#include <QGraphicsEffect>
#include <QWidget>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTimer>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QDesktopServices>
#include <QUrl>
#include <QVector>
#include <functional>
#include <algorithm>

namespace UI {
class NotificationRevealEffect final : public QGraphicsEffect {
public:
    explicit NotificationRevealEffect(QObject* parent) : QGraphicsEffect(parent) {}
    void setProgress(qreal value, bool entering) { m_progress=value; m_entering=entering; update(); }
    qreal progress() const { return m_progress; }
protected:
    void draw(QPainter* painter) override {
        QPoint offset;
        const auto pixmap=sourcePixmap(Qt::LogicalCoordinates,&offset,QGraphicsEffect::NoPad);
        painter->save();
        const auto bounds=sourceBoundingRect(Qt::LogicalCoordinates);
        const qreal scale=0.92+0.08*m_progress;
        painter->setOpacity(m_progress);
        painter->translate(bounds.center()+QPointF(0,m_entering?12*(1-m_progress):0));
        painter->scale(scale,scale);
        painter->translate(-bounds.center());
        painter->drawPixmap(offset,pixmap);
        painter->restore();
    }
private:
    qreal m_progress=0;
    bool m_entering=true;
};
// Bounded backdrop panels with clipped, independently animated contents.
class NotificationCenter : public QWidget {
public:
    explicit NotificationCenter(QWidget* canvas, std::function<void(const QString&)> openFolder = {}, std::function<void(QWidget*)> applyGlass = {})
        : QWidget(canvas, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus), m_openFolder(std::move(openFolder)), m_applyGlass(std::move(applyGlass)) {
        setObjectName("canvasNotifications");
        // Own an alpha backing store: Qt must never scroll/blit toast pixels into
        // the backing store of a WA_PaintOnScreen Direct3D canvas.
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_StaticContents, false);
        setAutoFillBackground(false);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_StyledBackground, false);
        canvas->window()->installEventFilter(this);
        m_layout = new QVBoxLayout(this); m_layout->setContentsMargins(0,0,0,0); m_layout->setSpacing(8);
        m_layout->setSizeConstraint(QLayout::SetNoConstraint);
        m_clock.start();
        m_timer.setInterval(200);
        connect(&m_timer, &QTimer::timeout, this, [this] {
            const auto now = m_clock.elapsed();
            for (int i=m_cards.size()-1; i>=0; --i) {
                if (m_cards[i].widget->underMouse() || m_cards[i].widget->property("gpuHovered").toBool()) m_cards[i].deadline = std::max(m_cards[i].deadline, now+1000);
                else if (m_cards[i].deadline<=now) removeCard(m_cards[i].widget);
            }
        });
        canvas->installEventFilter(this);
        if (qApp) qApp->installEventFilter(this);
        hide();
        new NotificationPreferences::Observer(this,[this]{
            m_notificationsEnabled=NotificationPreferences::enabled();m_durationMs=NotificationPreferences::seconds()*1000;
            m_mode=NotificationPreferences::mode();
            for(int i=m_cards.size()-1;i>=0;--i)
                if(!m_notificationsEnabled||(m_mode==NotificationPreferences::Mode::Important&&!m_cards[i].important))removeCard(m_cards[i].widget,false);
            for(auto& card:m_cards)card.deadline=m_clock.elapsed()+m_durationMs;
            syncVisibility();
        });
    }
    void setGpuEnabled(bool enabled) { m_gpuEnabled=enabled; syncVisibility(); }
    std::vector<Rendering::NotificationOverlay> gpuOverlays() {
        std::vector<Rendering::NotificationOverlay> result;
        if (!m_gpuEnabled || !gpuVisible()) return result;
        for (int i=0;i<m_layout->count();++i) {
            auto* slot=m_layout->itemAt(i)->widget();
            auto* card=slot->findChild<QFrame*>(QString(),Qt::FindDirectChildrenOnly);
            if (!card) continue;
            auto* effect=static_cast<NotificationRevealEffect*>(card->graphicsEffect());
            const float progress=float(effect->progress());
            if(progress<=0.001f)continue;
            auto image=card->property("gpuContent").value<QImage>();
            const bool hovered=card->property("gpuHovered").toBool();
            if (image.size()!=card->size() || hovered!=card->property("gpuCapturedHover").toBool() || image.isNull()) {
                card->ensurePolished(); card->layout()->activate();
                image=QImage(card->size(),QImage::Format_RGBA8888);image.fill(Qt::transparent);
                QPainter painter(&image);
                for(auto* child:card->findChildren<QWidget*>(QString(),Qt::FindDirectChildrenOnly))
                    if(!child->isHidden())child->render(&painter,child->pos(),QRegion(),QWidget::DrawChildren);
                painter.end();
                card->setProperty("gpuContent",image);card->setProperty("gpuCapturedHover",hovered);
            }
            const float scale=0.92f+0.08f*progress;
            const QPoint pos=gpuAnchor()+slot->pos()+card->pos();
            const float w=card->width()*scale,h=card->height()*scale;
            const float slide=card->objectName()=="toastClosingCard"?0.f:12.f*(1-progress);
            result.push_back({card->property("gpuId").toULongLong(),
                {float(pos.x())+(card->width()-w)*.5f,float(pos.y())+(card->height()-h)*.5f+slide,w,h},
                image,card->property("gpuAccent").value<QColor>(),progress,scale});
        }
        return result;
    }
    void setTopOffset(int offset) { m_topOffset=offset; reposition(); }
    void setRightOffset(int offset) {m_rightOffset=std::max(16,offset);reposition();if(parentWidget())parentWidget()->update();}
    int count() const { return m_cards.size(); }
    void showNotification(const QString& message, const QString& severity="info", const QString& filePath={}, int durationMs=0,bool important=false) {
        // Use the mode currently shown by the bell, including queued notifications.
        m_mode=NotificationPreferences::mode();
        m_notificationsEnabled=m_mode!=NotificationPreferences::Mode::None;
        important=important||!filePath.isEmpty();
        if (!m_notificationsEnabled || (m_mode==NotificationPreferences::Mode::Important&&!important) || message.trimmed().isEmpty()) return;
        const qint64 lifetime = durationMs>0 ? durationMs : m_durationMs;
        for (auto& card : m_cards) if (card.message==message && card.path==filePath) {
            card.important=card.important||important;
            card.deadline=m_clock.elapsed()+lifetime; syncVisibility(); return;
        }
        while (m_cards.size()>=4) removeCard(m_cards.first().widget, false);
        auto* slot = new QWidget(this);
        slot->setAutoFillBackground(false);
        slot->setAttribute(Qt::WA_StaticContents, false);
        auto* card = new GlassPanel(slot, 9.0f); card->setObjectName("toastCard");
        card->setProperty("glassClipToParent", true);
        card->setProperty("gpuId",++m_nextGpuId);
        card->setAttribute(Qt::WA_StaticContents, false);
        const QString accent = severity=="error" ? "#f87171" : severity=="warning" ? "#fbbf24" : severity=="success" ? "#34d399" : Theme::icon(QColor("#38bdf8")).name();
        card->setProperty("gpuAccent",QColor(accent));
        card->setStyleSheet("QFrame#toastCard, QFrame#toastClosingCard { background: transparent; border: 1px solid #33465f; border-left: 3px solid "+accent+"; border-radius: 9px; } QLabel { background: transparent; border: none; color: #e2e8f0; } QPushButton { background: #1e3048; color: #7dd3fc; border: 1px solid #354c68; border-radius: 5px; padding: 5px 10px; } QPushButton:hover { background: #29425e; border-color: #38bdf8; } QPushButton:focus { outline: none; }");
        auto* body=new QVBoxLayout(card); body->setContentsMargins(12,10,10,10); body->setSpacing(7);
        auto* row=new QHBoxLayout; auto* label=new QLabel(message,card);
        label->setObjectName("toastMessage"); label->setTextFormat(Qt::PlainText); label->setWordWrap(true);
        row->addWidget(label,1);
        auto* close=new QPushButton(QString::fromUtf8("×"),card); close->setObjectName("toastClose"); close->setFixedSize(24,24); close->setStyleSheet("padding: 0; background: transparent; border: none; color: #94a3b8; font-size: 18px;"); close->setCursor(Qt::PointingHandCursor); close->setToolTip("Закрыть уведомление");
        row->addWidget(close,0,Qt::AlignTop); body->addLayout(row);
        connect(close,&QPushButton::clicked,this,[this,card]{removeCard(card);});
        if (!filePath.isEmpty()) {
            auto* file=new QLabel(QFileInfo(filePath).fileName(),card); file->setObjectName("toastFile"); file->setTextFormat(Qt::PlainText); file->setWordWrap(true); file->setToolTip(filePath); file->setStyleSheet("color: #94a3b8;"); body->addWidget(file);
            auto* open=new QPushButton("Открыть папку",card); open->setObjectName("toastOpenFolder"); open->setCursor(Qt::PointingHandCursor); body->addWidget(open,0,Qt::AlignLeft);
            connect(open,&QPushButton::clicked,this,[this,filePath] {
                const QFileInfo info(filePath); const auto folder=info.isDir()?info.absoluteFilePath():info.absolutePath();
                if (m_openFolder) m_openFolder(folder);
                else if (!QDesktopServices::openUrl(QUrl::fromLocalFile(folder))) showNotification("Не удалось открыть папку", "error");
            });
        }
        if (m_applyGlass) m_applyGlass(card);
        card->setGraphicsEffect(new NotificationRevealEffect(card));
        m_cards.push_back({card,message,filePath,m_clock.elapsed()+lifetime,important});
        m_layout->addWidget(slot); reposition();
        slot->setFixedHeight(card->heightForWidth(width())>=0 ? card->heightForWidth(width()) : card->sizeHint().height());
        card->resize(width(),slot->height());
        reposition(); slot->show(); card->show(); syncVisibility(); m_timer.start();
        animateCard(card, true);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        // Source replaces old alpha, including the exposed region and rounded
        // corners. SourceOver/transparent fill would leave previous pixels intact.
        QPainter painter(this);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(rect(),Qt::transparent);
    }
    bool eventFilter(QObject* object,QEvent* event) override {
        if (object==QCoreApplication::instance() && event->type()==Services::Notifications::eventType()) {
            const auto* notification=static_cast<Services::Notifications::Event*>(event);
            const auto severity=notification->severity.toLower();
            const auto level=severity=="error"?Services::LogLevel::Error:severity=="success"?Services::LogLevel::Success:
                (severity=="warning"||severity=="warn")?Services::LogLevel::Warning:Services::LogLevel::Info;
            Services::LogService::instance().addLog(level,"System",notification->message,notification->filePath);
            showNotification(notification->message,notification->severity,notification->filePath,0,notification->important); return true;
        }
        if(m_gpuEnabled && parentWidget() && (object==parentWidget() || object==parentWidget()->window()) &&
            (event->type()==QEvent::Leave || event->type()==QEvent::WindowDeactivate || event->type()==QEvent::Hide)) {
            m_gpuPressed.clear();
            for(const auto& card:m_cards) {
                card.widget->setProperty("gpuHovered",false);
                card.widget->setProperty("gpuContent",QImage());
                for(auto* button:card.widget->findChildren<QPushButton*>())button->setAttribute(Qt::WA_UnderMouse,false);
            }
            parentWidget()->update();
        }
        if (m_gpuEnabled && object==parentWidget() && gpuVisible() &&
            (event->type()==QEvent::MouseMove || event->type()==QEvent::MouseButtonPress || event->type()==QEvent::MouseButtonRelease)) {
            auto* mouse=static_cast<QMouseEvent*>(event);
            bool inside=false;
            for(int i=0;i<m_layout->count();++i) {
                auto* slot=m_layout->itemAt(i)->widget();
                auto* card=slot->findChild<QFrame*>(QString(),Qt::FindDirectChildrenOnly);
                if(!card)continue;
                auto* reveal=static_cast<NotificationRevealEffect*>(card->graphicsEffect());
                const qreal scale=.92+.08*reveal->progress();
                QPointF local=parentWidget()->mapFromGlobal(mouse->globalPosition().toPoint())-gpuAnchor()-slot->pos()-card->pos();
                local-=QPointF(card->width()*(1-scale)*.5,card->height()*(1-scale)*.5+
                    (card->objectName()=="toastClosingCard"?0:12*(1-reveal->progress())));
                local/=scale;
                const bool hovered=card->rect().contains(local.toPoint());
                card->setProperty("gpuHovered",hovered);
                for(auto* button:card->findChildren<QPushButton*>()) {
                    const bool buttonHover=hovered && button->geometry().contains(local.toPoint());
                    if(buttonHover!=button->testAttribute(Qt::WA_UnderMouse)) {
                        button->setAttribute(Qt::WA_UnderMouse,buttonHover);
                        card->setProperty("gpuContent",QImage());
                    }
                    if(buttonHover && button->isEnabled() && mouse->button()==Qt::LeftButton) {
                        if(event->type()==QEvent::MouseButtonPress)m_gpuPressed=button;
                        if(event->type()==QEvent::MouseButtonRelease && m_gpuPressed==button){m_gpuPressed.clear();button->click();}
                    }
                }
                inside|=hovered;
            }
            if(event->type()==QEvent::MouseButtonRelease)m_gpuPressed.clear();
            parentWidget()->update();
            if(inside){mouse->accept();return true;}
        }
        if (parentWidget() && (object==parentWidget() || object==parentWidget()->window())) {
            if (event->type()==QEvent::Resize || event->type()==QEvent::Move) reposition();
            if (event->type()==QEvent::Hide || event->type()==QEvent::WindowDeactivate) hide();
            if (event->type()==QEvent::WindowStateChange && parentWidget()->window()->isMinimized()) hide();
            // Activation/show/state events arrive before Qt finishes updating the
            // owner flags. Check the completed state without activating this layer.
            if (event->type()==QEvent::Show || event->type()==QEvent::WindowActivate || event->type()==QEvent::WindowStateChange)
                QTimer::singleShot(0,this,[this]{reposition();syncVisibility();if(parentWidget())parentWidget()->update();});
        }
        if (object==QCoreApplication::instance()) {
            if(event->type()==QEvent::ApplicationDeactivate){hide();if(parentWidget())parentWidget()->update();}
            if(event->type()==QEvent::ApplicationActivate || event->type()==QEvent::ApplicationStateChange)
                QTimer::singleShot(0,this,[this]{syncVisibility();if(parentWidget())parentWidget()->update();});
        }
        return QWidget::eventFilter(object,event);
    }
private:
    struct Card {QFrame* widget; QString message,path; qint64 deadline; bool important;};
    QVector<Card> m_cards; QVBoxLayout* m_layout{}; QTimer m_timer; QElapsedTimer m_clock; int m_topOffset{150};
    std::function<void(const QString&)> m_openFolder;
    std::function<void(QWidget*)> m_applyGlass;
    bool m_notificationsEnabled=true;
    NotificationPreferences::Mode m_mode=NotificationPreferences::Mode::All;
    int m_rightOffset=16;
    int m_durationMs=6000;
    bool m_gpuEnabled=false;
    quint64 m_nextGpuId=0;
    QPointer<QPushButton> m_gpuPressed;
    QPoint gpuAnchor() const {
        if(!parentWidget())return {};
        return {std::max(0,parentWidget()->width()-width()-m_rightOffset),
                std::clamp(m_topOffset,0,std::max(0,parentWidget()->height()-1))};
    }
    bool gpuVisible() const {
        const auto* canvas=parentWidget();
        const auto* owner=canvas?canvas->window():nullptr;
        return m_notificationsEnabled && canvas && canvas->isVisible() && owner && owner->isVisible() &&
            !owner->isMinimized() && owner->isActiveWindow() && m_layout->count()>0;
    }
    void syncVisibility() {
        if(m_gpuEnabled){hide();return;}

        const auto* canvas=parentWidget();
        const auto* owner=canvas?canvas->window():nullptr;
        // isVisible() remains true for a minimized owner. A Qt::Tool window also
        // has its own native stacking, so explicitly bind it to the active canvas.
        if(m_notificationsEnabled && canvas && canvas->isVisible() && owner && owner->isVisible() &&
           !owner->isMinimized() && owner->isActiveWindow() && m_layout->count()>0) {
            show();raise();
        } else hide();
    }
    void animateCard(QFrame* card, bool entering) {
        auto* slot=card->parentWidget();
        auto* animation=new QVariantAnimation(slot);
        animation->setDuration(entering ? 360 : 260);
        animation->setEasingCurve(entering ? QEasingCurve::OutCubic : QEasingCurve::InOutCubic);
        auto* effect=static_cast<NotificationRevealEffect*>(card->graphicsEffect());
        animation->setStartValue(entering ? 0.0 : effect->progress());
        animation->setEndValue(entering ? 1.0 : 0.0);
        effect->setProgress(animation->startValue().toReal(),entering);
        connect(animation,&QVariantAnimation::valueChanged,card,[this,effect,slot,entering](const QVariant& value) {
            effect->setProgress(value.toReal(),entering);
            slot->update(); update();
            if(parentWidget())parentWidget()->update();
        });
        connect(animation,&QVariantAnimation::finished,this,[this,slot,animation,entering] {
            animation->deleteLater();
            if (!entering) {
                m_layout->removeWidget(slot); slot->hide(); slot->deleteLater();
                update(); if (parentWidget()) parentWidget()->update();
                if (m_cards.isEmpty() && m_layout->count()==0) hide();
                else reposition();
            }
        });
        animation->start();
    }
    void removeCard(QFrame* card, bool animated = true) {
        for(int i=0;i<m_cards.size();++i) if(m_cards[i].widget==card) {m_cards.removeAt(i);break;}
        card->setObjectName("toastClosingCard");
        for (auto* button : card->findChildren<QPushButton*>()) { button->setObjectName("toastClosingButton"); button->setEnabled(false); }
        for (auto* animation : card->parentWidget()->findChildren<QVariantAnimation*>()) { animation->stop(); animation->deleteLater(); }
        if (animated) animateCard(card,false);
        else { auto* slot=card->parentWidget(); m_layout->removeWidget(slot); slot->hide(); slot->deleteLater(); reposition(); }
        if(m_cards.isEmpty()) m_timer.stop();
    }
    void reposition() {
        if(!parentWidget()) return;
        const int width=std::max(1,std::min(380,parentWidget()->width()-m_rightOffset-16));
        setFixedWidth(width);
        // Reserve the full height for every slot, including cards fading out.
        // Explicit positions avoid stale layout geometry after the tool window resizes.
        QVector<QPoint> visualPositions;
        for(int i=0;i<m_layout->count();++i) {
            auto* slot=m_layout->itemAt(i)->widget();
            auto* card=slot->findChild<QFrame*>(QString(),Qt::FindDirectChildrenOnly);
            visualPositions.push_back(slot->pos()+(card?card->pos():QPoint()));
        }
        int height=0;
        for (int i=0;i<m_layout->count();++i) {
            auto* slot=m_layout->itemAt(i)->widget();
            auto* card=slot->findChild<QFrame*>(QString(),Qt::FindDirectChildrenOnly);
            if (!card) continue;
            const int cardHeight=std::max(1,card->heightForWidth(width)>=0 ? card->heightForWidth(width) : card->sizeHint().height());
            slot->setFixedHeight(cardHeight);
            card->resize(width,cardHeight);
            height+=cardHeight+(i>0?8:0);
        }
        const int top=std::clamp(m_topOffset,0,std::max(0,parentWidget()->height()-1));
        const int visibleHeight=std::max(1,std::min(height,parentWidget()->height()-top));
        const QPoint position=parentWidget()->mapToGlobal(gpuAnchor());
        setGeometry(QRect(position,QSize(width,visibleHeight)));
        m_layout->invalidate(); m_layout->activate();
        int y=0;
        for (int i=0;i<m_layout->count();++i) {
            auto* slot=m_layout->itemAt(i)->widget();
            const QPoint target(0,y);
            auto* card=slot->findChild<QFrame*>(QString(),Qt::FindDirectChildrenOnly);
            const bool initialized=slot->property("toastPositionInitialized").toBool();
            const bool changed=!initialized || slot->property("toastTargetPosition").toPoint()!=target;
            slot->setGeometry(QRect(target,QSize(width,slot->height())));
            if(card && changed) {
                for(auto* animation:card->findChildren<QVariantAnimation*>("toastReflowAnimation",Qt::FindDirectChildrenOnly)) {animation->stop();animation->deleteLater();}
                const QPoint displacement=initialized?visualPositions[i]-target:QPoint();
                card->move(displacement);
                if(!displacement.isNull()) {
                    auto* motion=new QVariantAnimation(card);
                    motion->setObjectName("toastReflowAnimation");
                    motion->setDuration(360);motion->setEasingCurve(QEasingCurve::OutCubic);
                    motion->setStartValue(displacement);motion->setEndValue(QPoint());
                    connect(motion,&QVariantAnimation::valueChanged,card,[this,card](const QVariant& value){card->move(value.toPoint());if(parentWidget())parentWidget()->update();});
                    connect(motion,&QVariantAnimation::finished,motion,&QObject::deleteLater);
                    motion->start();
                }
            }
            slot->setProperty("toastPositionInitialized",true);
            slot->setProperty("toastTargetPosition",target);
            y+=slot->height()+8;
        }
        update();
        if(isVisible())syncVisibility();
    }
};
}
