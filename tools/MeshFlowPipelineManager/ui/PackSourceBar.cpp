#include "PackSourceBar.h"
#include "MeshFlowTheme.h"
#include "Widgets.h"
#include "modules/Projects/PackInspector.h"
#include "modules/Projects/ProjectStore.h"
#include <QAbstractItemView>
#include <QComboBox>
#include <QCompleter>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>
#include <QUrl>
#include <QWheelEvent>

namespace MeshFlow::Ui {
namespace {
// The pack list is read again every time it is opened; the wheel never switches the pack.
class PackCombo final : public QComboBox {
public:
    PackCombo(std::function<void()> refresh,QWidget* parent):QComboBox(parent),m_refresh(std::move(refresh)) {}
    void showPopup() override {m_refresh();QComboBox::showPopup();}
protected:
    void wheelEvent(QWheelEvent* event) override {event->ignore();}
private:
    std::function<void()> m_refresh;
};
// Green: finished; amber: started and not finished. Fresh packs get an empty space.
QColor phaseColor(const QJsonObject& phases) {
    if(phases.value("finished").toBool())return Theme::ok;
    const QString first=phases.value("phase1").toString(),second=phases.value("phase2").toString();
    if(first==QLatin1String("failed") || second==QLatin1String("failed"))return Theme::error;
    if(first!=QLatin1String("none") || second!=QLatin1String("none"))return Theme::warning;
    return Qt::transparent;
}
QIcon dot(const QColor& color) {
    QPixmap pixmap(24,24);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(QRectF(5,5,14,14));
    return QIcon(pixmap);
}
}

PackSourceBar::PackSourceBar(QWidget* parent):QWidget(parent) {
    setObjectName("packSourceBar");
    auto* row=new QHBoxLayout(this);
    row->setContentsMargins(18,0,18,10);
    row->setSpacing(8);
    auto* label=new QLabel("Source",this);
    label->setObjectName("packSourceLabel");
    row->addWidget(label);
    auto* search=new QPushButton(this);
    search->setObjectName("packSearch");
    search->setIcon(Theme::icon("scan",16));
    search->setToolTip("Search the packs: type part of a name or paste a folder path");
    search->setCursor(Qt::PointingHandCursor);
    search->setAutoDefault(false);
    connect(search,&QPushButton::clicked,this,&PackSourceBar::startSearch);
    row->addWidget(search);
    m_edit=new PackCombo([this]{reloadPacks();},this);
    m_edit->setEditable(true);
    m_edit->setInsertPolicy(QComboBox::NoInsert);
    m_edit->setMaxVisibleItems(20);
    m_edit->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_edit->setMinimumContentsLength(24);
    m_edit->lineEdit()->installEventFilter(this);
    // Type any part of a pack name to filter the list.
    auto* completer=new QCompleter(m_edit->model(),m_edit);
    completer->setCompletionMode(QCompleter::PopupCompletion);
    completer->setFilterMode(Qt::MatchContains);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setMaxVisibleItems(20);
    m_edit->setCompleter(completer);
    connect(completer,qOverload<const QModelIndex&>(&QCompleter::activated),this,[this](const QModelIndex& index){
        setSearching(false);
        commit(index.data(Qt::DisplayRole).toString());
    });
    connect(m_edit,&QComboBox::activated,this,[this](int index){setSearching(false);commit(m_edit->itemData(index).toString());});
    connect(m_edit->lineEdit(),&QLineEdit::editingFinished,this,[this]{
        if(!m_searching)return;
        const QString text=m_edit->currentText().trimmed();
        setSearching(false);
        // An abandoned search keeps the chosen pack.
        if(text.isEmpty())showRoot();else commit(text);
    });
    row->addWidget(m_edit,1);
    setSearching(false);
    m_status=makeChip({},ChipState::Idle,this);
    row->addWidget(m_status);

    const auto button=[this,row](const QString& text,const QString& icon,const QString& tip) {
        auto* b=new QPushButton(text,this);
        if(!icon.isEmpty())b->setIcon(Theme::icon(icon,16));
        b->setToolTip(tip);
        b->setCursor(Qt::PointingHandCursor);
        b->setAutoDefault(false);
        row->addWidget(b);
        return b;
    };
    auto* create=button("New pack…","box","Create a new asset pack from a source ZIP");
    create->setObjectName("packNew");
    connect(create,&QPushButton::clicked,this,&PackSourceBar::newPackRequested);
    connect(button({},"reload","Refresh the pack list"),&QPushButton::clicked,this,&PackSourceBar::reloadPacks);
    m_open=button("Open folder",{},"Show the selected pack in Explorer");
    connect(static_cast<QPushButton*>(m_open),&QPushButton::clicked,this,&PackSourceBar::openFolder);
    connect(button("Catalog",{},"Show the pack catalog in Explorer"),&QPushButton::clicked,this,&PackSourceBar::openLibrary);
    connect(button({},"gear","Change the pack catalog folder"),&QPushButton::clicked,this,&PackSourceBar::chooseLibrary);
    connect(button("Browse…","folder","Choose a pack folder outside the catalog"),&QPushButton::clicked,this,&PackSourceBar::chooseFolder);
    reloadPacks();
    // Blender and the cleanup change a pack while it stays selected.
    auto* timer=new QTimer(this);
    connect(timer,&QTimer::timeout,this,&PackSourceBar::updateState);
    timer->start(4000);
}

QString PackSourceBar::root() const {return m_root;}

void PackSourceBar::reloadPacks() {
    m_library=Projects::ProjectStore().library();
    const QString typed=m_edit->currentText();
    const QSignalBlocker blocker(m_edit);
    m_edit->clear();
    for(const auto& pack:Projects::findPacks(m_library)) {
        m_edit->addItem(QFileInfo(pack).fileName(),pack);
        const auto phases=Projects::blenderPhases(pack);
        const int item=m_edit->count()-1;
        m_edit->setItemIcon(item,dot(phaseColor(phases)));
        const bool finished=phases.value("finished").toBool();
        if(finished)m_edit->setItemData(item,QColor(Theme::ok),Qt::ForegroundRole);
        m_edit->setItemData(item,QStringLiteral("%1\n%2%3").arg(QDir::toNativeSeparators(pack),
            finished?QStringLiteral("Finished · "):QString(),phases.value("summary").toString()),Qt::ToolTipRole);
    }
    // Keep what the field showed: reloading must not change the selected pack.
    if(m_root.isEmpty()) {m_edit->setCurrentIndex(-1);m_edit->setEditText(typed);}
    else showRoot();
    updateState();
}

void PackSourceBar::showRoot() {
    const QSignalBlocker blocker(m_edit);
    int index=-1;
    for(int i=0;i<m_edit->count();++i)if(m_edit->itemData(i).toString().compare(m_root,Qt::CaseInsensitive)==0)index=i;
    m_edit->setCurrentIndex(index);
    m_edit->setEditText(index>=0?m_edit->itemText(index):QDir::toNativeSeparators(m_root));
}

QString PackSourceBar::resolve(const QString& text) const {
    const QString trimmed=text.trimmed();
    if(trimmed.isEmpty())return {};
    for(int i=0;i<m_edit->count();++i)
        if(m_edit->itemText(i).compare(trimmed,Qt::CaseInsensitive)==0)return m_edit->itemData(i).toString();
    return QDir::cleanPath(QDir::fromNativeSeparators(trimmed));
}

void PackSourceBar::setRootSilently(const QString& root) {
    const QString text=root.trimmed();
    m_root=text.isEmpty()?QString():QDir::cleanPath(QDir::fromNativeSeparators(text));
    showRoot();
    updateState();
}
void PackSourceBar::commit(const QString& text) {
    QString clean=resolve(text);
    // A half-typed search is not a folder: keep the current pack.
    if(!clean.isEmpty() && !QDir::isAbsolutePath(clean)) {showRoot();return;}
    if(clean.compare(m_root,Qt::CaseInsensitive)==0) {showRoot();return;}
    m_root=clean;
    showRoot();
    updateState();
    emit rootChanged(m_root);
}
void PackSourceBar::setSearching(bool searching) {
    m_searching=searching;
    auto* line=m_edit->lineEdit();
    line->setReadOnly(!searching);
    line->setCursor(searching?Qt::IBeamCursor:Qt::PointingHandCursor);
    line->setPlaceholderText(searching?QStringLiteral("Type part of a pack name or paste a path…")
                                      :QStringLiteral("Choose an asset pack"));
}
void PackSourceBar::startSearch() {
    reloadPacks();
    setSearching(true);
    {
        const QSignalBlocker blocker(m_edit);
        m_edit->setEditText({});
    }
    m_edit->lineEdit()->setFocus(Qt::OtherFocusReason);
    if(auto* completer=m_edit->completer()) {
        completer->setCompletionPrefix({});
        completer->complete();
    }
}
bool PackSourceBar::eventFilter(QObject* watched,QEvent* event) {
    if(m_edit && watched==m_edit->lineEdit()) {
        const auto type=event->type();
        if(!m_searching && (type==QEvent::MouseButtonPress || type==QEvent::MouseButtonDblClick || type==QEvent::MouseButtonRelease)
           && static_cast<QMouseEvent*>(event)->button()==Qt::LeftButton) {
            // Opened on release, so the release cannot pick an item by accident.
            if(type==QEvent::MouseButtonRelease)m_edit->showPopup();
            return true;
        }
        const bool escape=type==QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key()==Qt::Key_Escape;
        const bool left=type==QEvent::FocusOut && static_cast<QFocusEvent*>(event)->reason()!=Qt::PopupFocusReason;
        if(m_searching && (escape || (left && m_edit->currentText().trimmed().isEmpty()))) {
            setSearching(false);
            showRoot();
            if(escape)return true;
        }
    }
    return QWidget::eventFilter(watched,event);
}
void PackSourceBar::chooseFolder() {
    const auto dir=QFileDialog::getExistingDirectory(this,"Choose the asset pack folder",m_root.isEmpty()?m_library:m_root);
    if(!dir.isEmpty())commit(dir);
}
void PackSourceBar::openFolder() {
    if(!m_root.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(m_root));
}
void PackSourceBar::openLibrary() {
    if(QFileInfo(m_library).isDir())QDesktopServices::openUrl(QUrl::fromLocalFile(m_library));
    else QMessageBox::information(this,"MeshFlow",QStringLiteral("The pack catalog was not found: %1").arg(QDir::toNativeSeparators(m_library)));
}
void PackSourceBar::chooseLibrary() {
    const auto dir=QFileDialog::getExistingDirectory(this,"Choose the pack catalog folder",m_library);
    if(dir.isEmpty())return;
    QString error;
    Projects::ProjectStore().scan(dir,&error); // also remembers the catalog for Project Status
    if(!error.isEmpty())QMessageBox::warning(this,"MeshFlow",error);
    reloadPacks();
}
void PackSourceBar::updateState() {
    const bool exists=!m_root.isEmpty() && QFileInfo(m_root).isDir();
    m_open->setEnabled(exists);
    const auto phases=exists?Projects::blenderPhases(m_root):QJsonObject();
    const bool finished=phases.value("finished").toBool();
    const bool firstDone=phases.value("phase1").toString()==QLatin1String("done");
    const bool failed=phases.value("phase1").toString()==QLatin1String("failed") || phases.value("phase2").toString()==QLatin1String("failed");
    m_status->setVisible(finished || firstDone || failed);
    if(finished)setChip(m_status,QStringLiteral("Finished · Завершен"),ChipState::Ready);
    else if(failed)setChip(m_status,QStringLiteral("Blender failed"),ChipState::Error);
    else if(firstDone)setChip(m_status,QStringLiteral("Phase 1 finished"),ChipState::Warning);
    m_status->setToolTip(phases.value("summary").toString());
    // Only the colour: the field keeps the combo box's own frame and padding.
    const QString color=!m_root.isEmpty() && !exists?QStringLiteral("#f0687a"):finished?QStringLiteral("#34d399"):QString();
    const QString style=color.isEmpty()?QString():QStringLiteral("color:%1;background:transparent;border:none;padding:0;margin:0;min-height:0;").arg(color);
    if(m_edit->lineEdit()->styleSheet()!=style)m_edit->lineEdit()->setStyleSheet(style);
    m_edit->setToolTip(m_root.isEmpty()?QStringLiteral("The asset pack every pipeline stage works on")
                                       :QDir::toNativeSeparators(m_root));
}
}
