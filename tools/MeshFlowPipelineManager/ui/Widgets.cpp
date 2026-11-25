#include "Widgets.h"
#include "MeshFlowTheme.h"
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QEvent>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QPushButton>
#include <QScrollArea>
#include <QStyle>
#include <QVBoxLayout>

namespace MeshFlow::Ui {
namespace {
const char* stateName(ChipState state) {
    switch(state){case ChipState::Ready:return "ready";case ChipState::Warning:return "warning";case ChipState::Error:return "error";case ChipState::Busy:return "busy";default:return "idle";}
}
}
QLabel* makeChip(const QString& text,ChipState state,QWidget* parent) {
    auto* chip=new QLabel(parent);
    chip->setProperty("chip",true);
    chip->setSizePolicy(QSizePolicy::Maximum,QSizePolicy::Fixed);
    setChip(chip,text,state);
    return chip;
}
void setChip(QLabel* chip,const QString& text,ChipState state) {
    chip->setText(text);
    chip->setProperty("state",stateName(state));
    chip->style()->unpolish(chip);
    chip->style()->polish(chip);
}
QFrame* makeCard(QWidget* parent) {
    auto* card=new QFrame(parent);
    card->setObjectName("card");
    card->setAttribute(Qt::WA_StyledBackground);
    return card;
}
QWidget* makePageHeader(const QString& iconKey,const QString& title,const QString& subtitle,QLabel** chipOut,QWidget* parent) {
    auto* header=new QWidget(parent);
    header->setObjectName("pageHeader");
    header->setAttribute(Qt::WA_StyledBackground);
    auto* row=new QHBoxLayout(header);
    row->setContentsMargins(18,12,18,12);
    row->setSpacing(12);
    auto* icon=new QLabel(header);
    icon->setPixmap(Theme::icon(iconKey,26,"#00d2ff").pixmap(26,26));
    row->addWidget(icon,0,Qt::AlignTop);
    auto* texts=new QVBoxLayout;
    texts->setSpacing(2);
    auto* titleLabel=new QLabel(title,header);
    titleLabel->setObjectName("pageTitle");
    texts->addWidget(titleLabel);
    if(!subtitle.isEmpty()) {
        auto* sub=new QLabel(subtitle,header);
        sub->setObjectName("pageSubtitle");
        sub->setWordWrap(true);
        texts->addWidget(sub);
    }
    row->addLayout(texts,1);
    if(chipOut) {
        *chipOut=makeChip({},ChipState::Idle,header);
        row->addWidget(*chipOut,0,Qt::AlignTop);
    }
    return header;
}
QLabel* makeMutedLabel(const QString& text,QWidget* parent) {
    auto* label=new QLabel(text,parent);
    label->setObjectName("cardText");
    label->setWordWrap(true);
    return label;
}
namespace {
class TitleButtonPlacer final : public QObject {
public:
    TitleButtonPlacer(QWidget* box,QWidget* button):QObject(box),m_box(box),m_button(button) {}
    bool eventFilter(QObject* watched,QEvent* event) override {
        if(watched==m_box && (event->type()==QEvent::Resize || event->type()==QEvent::Show))place();
        return false;
    }
    void place() {
        m_button->move(m_box->width()-m_button->width()-10,5);
        m_button->raise();
    }
private:
    QWidget* m_box;
    QWidget* m_button;
};
}
void pinToTitle(QGroupBox* box,QPushButton* button) {
    button->setParent(box);
    button->setFixedHeight(26);
    button->adjustSize();
    auto* placer=new TitleButtonPlacer(box,button);
    box->installEventFilter(placer);
    placer->place();
    button->show();
}
QScrollArea* makeScrollPane(QWidget* content,QWidget* parent) {
    auto* scroll=new QScrollArea(parent);
    scroll->setObjectName("paneScroll");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setSizeAdjustPolicy(QAbstractScrollArea::AdjustIgnored);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);
    return scroll;
}

namespace {
class WheelGuard final : public QObject {
public:
    using QObject::QObject;
protected:
    bool eventFilter(QObject* watched,QEvent* event) override {
        if(event->type()!=QEvent::Wheel)return false;
        auto* widget=qobject_cast<QWidget*>(watched);
        if(!widget)return false;
        // The spin box's inner line edit receives the wheel first: look at its owner.
        QWidget* field=widget;
        while(field && !qobject_cast<QAbstractSpinBox*>(field) && !qobject_cast<QComboBox*>(field))field=field->parentWidget();
        if(!field || field->hasFocus())return false;
        if(qobject_cast<QComboBox*>(field) && static_cast<QComboBox*>(field)->view() && static_cast<QComboBox*>(field)->view()->isVisible())return false;
        field->setFocusPolicy(Qt::StrongFocus);
        // Hand the wheel to the container so the page scrolls as if the field were not there.
        if(auto* parent=field->parentWidget())QCoreApplication::sendEvent(parent,event);
        return true;
    }
};
}
void installWheelGuard(QObject* application) {
    if(application)application->installEventFilter(new WheelGuard(application));
}
}
