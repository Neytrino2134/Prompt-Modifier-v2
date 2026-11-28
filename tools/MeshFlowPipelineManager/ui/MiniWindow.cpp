#include "MiniWindow.h"
#include "FlowBar.h"
#include "MeshFlowTheme.h"
#include "Notifications.h"
#include "Widgets.h"
#include "core/ActivityTracker.h"
#include "core/ToolDispatcher.h"
#include <QCloseEvent>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

namespace MeshFlow::Ui {
namespace {
constexpr int kWidth=348;
// A one-line label that elides instead of widening the window.
void setElided(QLabel* label,const QString& text,int width) {
    label->setText(label->fontMetrics().elidedText(text,Qt::ElideRight,width));
    label->setToolTip(label->text()==text?QString():text);
}
QLabel* plainLabel(const QString& name,QWidget* parent) {
    auto* label=new QLabel(parent);
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    return label;
}
QString ago(const QDateTime& time) {
    const qint64 s=qMax<qint64>(0,time.secsTo(QDateTime::currentDateTime()));
    if(s<60)return QStringLiteral("just now");
    if(s<3600)return QStringLiteral("%1 min ago").arg(s/60);
    if(s<86400)return QStringLiteral("%1 h ago").arg(s/3600);
    return time.toString(QStringLiteral("dd.MM HH:mm"));
}
}

MiniWindow::MiniWindow(ActivityTracker& tracker,ToolDispatcher& dispatcher,QWidget* parent)
    :QWidget(parent,Qt::Tool|Qt::FramelessWindowHint|Qt::WindowStaysOnTopHint),m_tracker(tracker),m_dispatcher(dispatcher) {
    setObjectName("miniWindow");
    setWindowTitle(QStringLiteral("MeshFlow Mini"));
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedWidth(kWidth);
    auto* layout=new QVBoxLayout(this);
    layout->setContentsMargins(14,10,14,14);
    layout->setSpacing(8);
    layout->setSizeConstraint(QLayout::SetFixedSize);

    auto* header=new QHBoxLayout;
    header->setSpacing(8);
    auto* logo=new QLabel(this);
    logo->setPixmap(QIcon(QStringLiteral(":/icons/PipelineManager.ico")).pixmap(24,24));
    header->addWidget(logo);
    auto* name=plainLabel("miniTitle",this);
    name->setText(QStringLiteral("MeshFlow"));
    header->addWidget(name);
    m_chip=makeChip(QString(),ChipState::Idle,this);
    header->addWidget(m_chip);
    header->addStretch(1);
    const auto button=[this,header](const QString& icon,const QString& tip) {
        auto* control=new QToolButton(this);
        control->setIcon(Theme::icon(icon,16));
        control->setIconSize(QSize(16,16));
        control->setFixedSize(26,26);
        control->setToolTip(tip);
        control->setAccessibleName(tip);
        control->setCursor(Qt::PointingHandCursor);
        control->setFocusPolicy(Qt::TabFocus);
        header->addWidget(control);
        return control;
    };
    connect(button("home","Open MeshFlow"),&QToolButton::clicked,this,[this]{emit openRequested({});});
    connect(button("close","Close mini window"),&QToolButton::clicked,this,[this]{setShown(false);});
    layout->addLayout(header);

    const auto fixedWidth=kWidth-28;
    auto* info=new QFrame(this);
    info->setObjectName("miniCard");
    auto* infoLayout=new QVBoxLayout(info);
    infoLayout->setContentsMargins(10,8,10,8);
    infoLayout->setSpacing(2);
    m_pack=plainLabel("miniText",info);
    m_info=plainLabel("miniMuted",info);
    infoLayout->addWidget(m_pack);
    infoLayout->addWidget(m_info);
    info->setFixedWidth(fixedWidth);
    layout->addWidget(info);

    const auto section=[this,layout](const QString& text) {
        auto* label=plainLabel("miniSection",this);
        label->setText(text);
        layout->addWidget(label);
    };
    section(QStringLiteral("RUNNING"));
    m_noRunning=plainLabel("miniMuted",this);
    m_noRunning->setText(QStringLiteral("Nothing is running"));
    layout->addWidget(m_noRunning);
    for(int i=0;i<kRunningRows;++i) {
        Running row;
        row.row=new QFrame(this);
        row.row->setObjectName("miniCard");
        row.row->setFixedWidth(fixedWidth);
        auto* column=new QVBoxLayout(row.row);
        column->setContentsMargins(10,8,10,9);
        column->setSpacing(5);
        auto* top=new QHBoxLayout;
        row.title=plainLabel("miniText",row.row);
        row.elapsed=plainLabel("miniTime",row.row);
        top->addWidget(row.title,1);
        top->addWidget(row.elapsed);
        column->addLayout(top);
        row.bar=new FlowBar(row.row);
        column->addWidget(row.bar);
        row.detail=plainLabel("miniMuted",row.row);
        column->addWidget(row.detail);
        layout->addWidget(row.row);
        m_running<<row;
    }
    m_moreRunning=plainLabel("miniMuted",this);
    layout->addWidget(m_moreRunning);

    section(QStringLiteral("RECENTLY COMPLETED"));
    m_noRecent=plainLabel("miniMuted",this);
    m_noRecent->setText(QStringLiteral("No completed tasks yet"));
    layout->addWidget(m_noRecent);
    for(int i=0;i<kRecentRows;++i) {
        Recent row;
        auto* item=new QPushButton(this);
        item->setObjectName("miniRecent");
        item->setFixedWidth(fixedWidth);
        item->setCursor(Qt::PointingHandCursor);
        item->setFocusPolicy(Qt::TabFocus);
        row.row=item;
        auto* line=new QHBoxLayout(item);
        line->setContentsMargins(10,6,10,6);
        line->setSpacing(8);
        auto* mark=plainLabel("miniCheck",item);
        mark->setText(QString(QChar(0x2713)));
        row.title=plainLabel("miniText",item);
        row.when=plainLabel("miniTime",item);
        for(auto* label:{mark,row.title,row.when})label->setAttribute(Qt::WA_TransparentForMouseEvents);
        line->addWidget(mark);
        line->addWidget(row.title,1);
        line->addWidget(row.when);
        item->setMinimumHeight(30);
        connect(item,&QPushButton::clicked,this,[this,i]{
            const auto recent=m_tracker.recentDone();
            if(i<recent.size())emit openRequested(recent.at(i).module);
        });
        layout->addWidget(item);
        m_recent<<row;
    }

    connect(&m_tracker,&ActivityTracker::changed,this,[this]{if(isVisible())refresh();});
    connect(&m_tracker,&ActivityTracker::taskFinished,this,[this](const ActivityEntry& entry){
        m_lastFailed=entry.state==ActivityState::Failed;
        m_lastWarned=entry.state==ActivityState::Done && entry.warnings>0;
        if(isVisible())refresh();
    });
    m_timer=new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer,&QTimer::timeout,this,&MiniWindow::refresh);
}

void MiniWindow::setPack(const QString& root) {
    const QString name=root.isEmpty()?QStringLiteral("not chosen"):QFileInfo(QDir::cleanPath(root)).fileName();
    setElided(m_pack,QStringLiteral("Pack: %1").arg(name),kWidth-60);
    m_pack->setToolTip(QDir::toNativeSeparators(root));
}

void MiniWindow::refresh() {
    const auto running=m_tracker.running();
    const int queued=m_tracker.queuedCount();
    if(!running.isEmpty()) {
        m_lastFailed=m_lastWarned=false;
        setChip(m_chip,QStringLiteral("Working · %1").arg(running.size()),ChipState::Busy);
    } else if(queued) {
        setChip(m_chip,QStringLiteral("Queued · %1").arg(queued),ChipState::Warning);
    } else if(m_lastFailed) {
        setChip(m_chip,QStringLiteral("Last task failed"),ChipState::Error);
    } else if(m_lastWarned) {
        setChip(m_chip,QStringLiteral("Finished with warnings"),ChipState::Warning);
    } else {
        setChip(m_chip,QStringLiteral("Ready"),ChipState::Ready);
    }
    m_info->setText(QStringLiteral("Agent control %1  ·  Queued %2").arg(m_dispatcher.agentAutoApprove()?QStringLiteral("on"):QStringLiteral("off")).arg(queued));

    m_noRunning->setVisible(running.isEmpty());
    for(int i=0;i<m_running.size();++i) {
        const auto& row=m_running.at(i);
        const bool used=i<running.size();
        row.row->setVisible(used);
        if(!used) {row.bar->setState(FlowBar::State::Idle);continue;}
        const auto& task=running.at(i);
        const QString percent=task.progress>=0?QStringLiteral("%1 %  ·  ").arg(int(task.progress*100)):QString();
        row.elapsed->setText(percent+clockText(task.durationMs));
        setElided(row.title,task.title,kWidth-60-row.elapsed->sizeHint().width());
        setElided(row.detail,task.detail.isEmpty()?QStringLiteral("Running…"):task.detail,kWidth-52);
        row.bar->setState(FlowBar::State::Running);
        row.bar->setProgress(task.progress);
    }
    const int hidden=int(running.size())-kRunningRows;
    m_moreRunning->setVisible(hidden>0);
    if(hidden>0)m_moreRunning->setText(QStringLiteral("and %1 more").arg(hidden));

    const auto recent=m_tracker.recentDone();
    m_noRecent->setVisible(recent.isEmpty());
    for(int i=0;i<m_recent.size();++i) {
        const auto& row=m_recent.at(i);
        const bool used=i<recent.size();
        row.row->setVisible(used);
        if(!used)continue;
        const auto& task=recent.at(i);
        row.when->setText(QStringLiteral("%1  ·  %2").arg(clockText(task.durationMs),ago(task.finishedAt)));
        setElided(row.title,task.title,kWidth-90-row.when->sizeHint().width());
        row.row->setToolTip(task.detail.isEmpty()?task.title:task.title+QStringLiteral("\n")+task.detail);
    }
}

bool MiniWindow::wasVisible() {return QSettings().value("mini/visible",false).toBool();}
void MiniWindow::setShown(bool shown) {
    QSettings().setValue("mini/visible",shown);
    if(shown) {
        refresh();
        if(!m_placed) {adjustSize();restorePosition();}
        show();
        raise();
    } else {
        hide();
    }
    emit shownChanged(shown);
}
void MiniWindow::restorePosition() {
    m_placed=true;
    const QSettings s;
    if(s.contains("mini/position")) {
        move(s.value("mini/position").toPoint());
        if(QGuiApplication::screenAt(frameGeometry().center())) {keepOnScreen();return;}
    }
    if(const auto* primary=QGuiApplication::primaryScreen()) {
        const QRect area=primary->availableGeometry();
        move(area.right()-width()-15,area.bottom()-height()-15);
    }
}
// The height follows the task list: a window at the bottom edge must not grow off screen.
void MiniWindow::keepOnScreen() {
    const auto* current=screen();
    if(!current)return;
    const QRect area=current->availableGeometry();
    const int x=qBound(area.left(),this->x(),qMax(area.left(),area.right()+1-width()));
    const int y=qBound(area.top(),this->y(),qMax(area.top(),area.bottom()+1-height()));
    if(QPoint(x,y)!=pos())move(x,y);
}
void MiniWindow::showEvent(QShowEvent* event) {QWidget::showEvent(event);m_timer->start();emit moved();}
void MiniWindow::hideEvent(QHideEvent* event) {
    QWidget::hideEvent(event);
    m_timer->stop();
    if(m_placed)QSettings().setValue("mini/position",pos());
}
void MiniWindow::moveEvent(QMoveEvent* event) {QWidget::moveEvent(event);if(isVisible())emit moved();}
void MiniWindow::mousePressEvent(QMouseEvent* event) {
    if(event->button()==Qt::LeftButton && windowHandle())windowHandle()->startSystemMove();
}
void MiniWindow::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if(isVisible()) {keepOnScreen();emit moved();}
}
void MiniWindow::keyPressEvent(QKeyEvent* event) {
    if(event->key()==Qt::Key_Escape) {setShown(false);return;}
    QWidget::keyPressEvent(event);
}
// Alt+F4 is the user closing it; the quitting application is not.
void MiniWindow::closeEvent(QCloseEvent* event) {
    if(event->spontaneous())setShown(false);
    event->accept();
}

void MiniWindow::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF card=QRectF(rect()).adjusted(0.5,0.5,-0.5,-0.5);
    QLinearGradient body(card.topLeft(),card.bottomLeft());
    body.setColorAt(0,QColor("#101f31"));
    body.setColorAt(1,QColor("#0b1420"));
    p.setBrush(body);
    p.setPen(QPen(QColor("#3a5a7c"),1));
    p.drawRoundedRect(card,14,14);
}
}
