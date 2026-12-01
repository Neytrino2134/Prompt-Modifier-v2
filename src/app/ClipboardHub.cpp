#include "ClipboardHub.h"
#include "DownloadSorterPage.h"
#include <QStackedWidget>
#include <QTabBar>
#include "WindowPin.h"
#include "../services/ClipboardHistory.h"
#include "../services/PromptLibrary.h"
#include "DialogChrome.h"
#include "UiDesign.h"
#include <QTreeWidget>
#include <QLineEdit>
#include <QComboBox>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QDateTime>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QImageReader>
#include <QMessageBox>
#include <QMap>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QSettings>
#include <QScrollBar>
#include <QHeaderView>
#include <QSlider>
#include <QTimer>
#include <QPointer>
#include <QTabWidget>
#include <QApplication>
#include <QClipboard>
#include <functional>
#include <QSet>
#include <QTreeWidgetItemIterator>
#include <QButtonGroup>
#include <QMouseEvent>
#include <QWindow>
#include <QGuiApplication>
#include <QPainter>
#include <QStyledItemDelegate>
#include <tuple>
#include "LoadingSpinner.h"
#include "../clipboardhub/PasteAsFileMenu.h"
#include <QCheckBox>
#include <QProcess>
#include <QDrag>
#include <QMimeData>
#include <QRegularExpression>
#include <QUrl>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <propsys.h>
#endif
namespace UI {
namespace {
// Paints the action buttons of every row so the list needs no per-row widgets.
// Kinds, left to right: c copy, v to canvas, a/A add prompt (A disabled), p/P pin (P pinned), d delete.
class RowActionsDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    // The hover buttons must sit exactly where the painted ones are: skip the CSS item padding.
    void updateEditorGeometry(QWidget* editor,const QStyleOptionViewItem& option,const QModelIndex& index) const override {
        // Mini rows: the widget is only as wide as its buttons, so clicks elsewhere still reach the row.
        if(index.column()==0){const int w=editor->sizeHint().width();editor->setGeometry(option.rect.right()+1-w,option.rect.y(),w,option.rect.height());}
        else editor->setGeometry(option.rect);
    }
    void paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index) const override {
        QStyledItemDelegate::paint(painter,option,index);
        const auto kinds=index.column()==0?index.data(Qt::UserRole+3).toString():index.data(Qt::UserRole).toString();if(kinds.isEmpty())return;
        // The hovered row carries real buttons; painting under them would show a shifted ghost.
        if(auto* view=qobject_cast<QAbstractItemView*>(parent());view && view->indexWidget(index))return;
        static const QIcon copy=VectorIcons::get(IconType::Copy,14,"#b8d2f0","#ffffff","#e3f4ff");
        static const QIcon canvas=VectorIcons::get(IconType::Image,14,"#b8d2f0","#ffffff","#e3f4ff");
        static const QIcon add=VectorIcons::get(IconType::PromptDoc,14,"#b8d2f0","#ffffff","#e3f4ff");
        static const QIcon pin=VectorIcons::get(IconType::PushPin,14,"#9abbdc","#00d2ff","#00d2ff");
        static const QIcon trash=VectorIcons::get(IconType::TrashCan,14,"#b8d2f0","#ffffff","#e3f4ff");
        static const QIcon close=VectorIcons::get(IconType::WinClose,14,"#b8d2f0","#ffffff","#e3f4ff");
        painter->save();painter->setRenderHint(QPainter::Antialiasing);painter->setPen(Qt::NoPen);
        // Same geometry as the hover row layout: 28px buttons, 3px spacing, 4px right margin, vertically centred.
        QRect box(option.rect.x()+option.rect.width()-4-28,option.rect.y()+(option.rect.height()-28)/2,28,28);
        for(int i=kinds.size()-1;i>=0;--i,box.translate(-31,0)) {
            const QChar kind=kinds[i];const bool on=kind=='P';
            painter->setBrush(QColor(on?"#007dbd":"#142438"));painter->drawRoundedRect(box,8,8);
            const QIcon& icon=kind=='c'?copy:kind=='v'?canvas:kind.toLower()=='a'?add:kind.toLower()=='p'?pin:kind=='x'?close:trash;
            icon.paint(painter,box.adjusted(7,7,-7,-7),Qt::AlignCenter,kind=='A'?QIcon::Disabled:QIcon::Normal,on?QIcon::On:QIcon::Off);
        }
        painter->restore();
    }
};
// Glyph centred on a transparent canvas of the list icon size, rendered at device resolution so edges stay smooth.
QIcon smoothGlyph(IconType type,const QSize& box,int glyph,const QString& color){
    const qreal ratio=qApp->devicePixelRatio()>1?qApp->devicePixelRatio():2.0;
    QPixmap canvas((box*ratio));canvas.setDevicePixelRatio(ratio);canvas.fill(Qt::transparent);
    QPainter painter(&canvas);painter.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
    VectorIcons::get(type,glyph*2,color,color,color).paint(&painter,QRect((box.width()-glyph)/2,(box.height()-glyph)/2,glyph,glyph));
    return QIcon(canvas);
}
// Thumbnails sit in a box of the same size as the text glyph, so text starts on one vertical line.
QIcon thumbnailInBox(const QPixmap& thumb,const QSize& box){
    const qreal ratio=thumb.devicePixelRatio();QPixmap canvas(box);canvas.fill(Qt::transparent);
    QPainter painter(&canvas);painter.drawPixmap((box.width()-int(thumb.width()/ratio))/2,(box.height()-int(thumb.height()/ratio))/2,thumb);
    return QIcon(canvas);
}
}
ClipboardHub::ClipboardHub(Services::ClipboardHistory* history, ClipboardHubTool::DownloadSorter* sorter)
    :QDialog(nullptr),m_history(history) {
    setObjectName("ClipboardHub");setWindowTitle("Clipboard HUB • Alt + Shift + V");setWindowIcon(QIcon(":/icons/clipboard-hub.ico"));setWindowFlags(Qt::Window|Qt::FramelessWindowHint|Qt::WindowMinMaxButtonsHint);setAttribute(Qt::WA_QuitOnClose,false);setModal(false);qApp->installEventFilter(this);setMouseTracking(true);resize(1000,720);setMinimumSize(720,480);
    auto* root=new QVBoxLayout(this);root->setContentsMargins(1,1,1,1);auto* titleBar=new DialogTitleBar(this);root->addWidget(titleBar);titleBar->setProperty("tooltipPlacement","Top");
    m_compactToggle=new QPushButton(titleBar);m_compactToggle->setObjectName("clipboardCompactToggle");m_compactToggle->setProperty("designIconOnly",true);m_compactToggle->setCheckable(false);
    static_cast<QHBoxLayout*>(titleBar->layout())->insertWidget(2,m_compactToggle);
    new HeaderAppearance::Observer(m_compactToggle,[this]{HeaderAppearance::button(m_compactToggle,false);m_compactToggle->setFixedWidth(m_compact?HeaderAppearance::size():54);m_compactToggle->setCursor(Qt::PointingHandCursor);m_compactToggle->setAutoDefault(false);});
    connect(m_compactToggle,&QPushButton::clicked,this,[this]{setCompactMode(!m_compact);});
    m_pinToggle=new QPushButton(titleBar);m_pinToggle->setObjectName("clipboardPinToggle");m_pinToggle->setProperty("designIconOnly",true);
    Design::iconButton(m_pinToggle,IconType::PushPin);m_pinToggle->setCheckable(true);m_pinToggle->setProperty("iconToggle",true);m_pinToggle->setToolTip("PIN — Поверх всех окон");
    m_pinToggle->setIcon(VectorIcons::get(IconType::PushPin,24,"#b4bdca","#00d2ff","#b4bdca")); // pinned = cyan icon, no filled background
    static_cast<QHBoxLayout*>(titleBar->layout())->insertWidget(3,m_pinToggle);
    HeaderAppearance::button(m_pinToggle);
    connect(m_pinToggle,&QPushButton::clicked,this,[this](bool pinned){setAlwaysOnTop(pinned);});
    setAlwaysOnTop(QSettings("PromptModifier2","PromptModifierApp").value("clipboard/always_on_top",false).toBool(),false);
    m_settingsToggle=new QPushButton(titleBar);m_settingsToggle->setObjectName("clipboardSettingsToggle");m_settingsToggle->setProperty("designIconOnly",true);m_settingsToggle->setProperty("iconToggle",true);
    Design::iconButton(m_settingsToggle,IconType::SettingsGear);m_settingsToggle->setIcon(VectorIcons::get(IconType::SettingsGear,24,"#b4bdca","#00d2ff","#b4bdca"));m_settingsToggle->setCheckable(true);m_settingsToggle->setToolTip("Настройки хранения Clipboard");
    static_cast<QHBoxLayout*>(titleBar->layout())->insertWidget(2,m_settingsToggle);HeaderAppearance::button(m_settingsToggle);
    connect(m_settingsToggle,&QPushButton::clicked,this,[this](bool open){m_settingsOpen=open;m_retentionPanel->setVisible(!m_compact && open);});
    {   // One light grey for every title bar icon (minimize / maximize / close come from DialogTitleBar).
        const auto grey=[](IconType type){return VectorIcons::get(type,24,"#b4bdca","#b4bdca","#b4bdca");};
        const auto bars=titleBar->findChildren<QPushButton*>();
        if(bars.size()>=3){bars[0]->setIcon(grey(IconType::WinMinimize));bars[1]->setIcon(grey(IconType::WinMaximize));bars[2]->setIcon(grey(IconType::WinClose));}
    }
    auto* content=new QWidget(this);auto* body=new QVBoxLayout(content);body->setContentsMargins(10,4,10,10);
    if(sorter) {
        m_modes = new QTabBar(this);
        m_modes->setObjectName("clipboardHubModes");
        m_modes->setExpanding(false);
        m_modes->addTab("Буфер обмена");
        m_modes->addTab("Сортировщик загрузок");
        root->addWidget(m_modes);
        m_pages = new QStackedWidget(this);
        m_pages->addWidget(content);
        auto* sorterPage = new DownloadSorterPage(sorter, m_pages);
        auto* sorterLayout = new QVBoxLayout;
        sorterLayout->setContentsMargins(10, 0, 10, 10);
        auto* wrapper = new QWidget(m_pages);
        wrapper->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
        wrapper->setLayout(sorterLayout);
        sorterLayout->addWidget(sorterPage);
        m_pages->addWidget(wrapper);
        root->addWidget(m_pages, 1);
        connect(m_modes, &QTabBar::currentChanged, this, [this](int page) { setSorterMode(page == 1); });
    } else {
        root->addWidget(content,1);
    }
    m_search=new QLineEdit(this);m_search->setObjectName("clipboardSearch");m_search->setPlaceholderText("Поиск в истории текста и изображений…");m_search->setClearButtonEnabled(true);
    // The combo boxes keep the filter/sort state; the toggle buttons below drive them.
    m_type=new QComboBox(this);m_type->setObjectName("clipboardType");m_type->addItem("Все типы","");m_type->addItem("Текст","text");m_type->addItem("Изображения","image");m_type->hide();
    m_group=new QComboBox(this);m_group->addItems({"По дате","По типу","Без группировки"});m_group->hide();
    m_filterBar=new QWidget(this);m_filterBar->setObjectName("clipboardFilterBar");auto* filters=new QHBoxLayout(m_filterBar);filters->setContentsMargins(0,0,0,0);filters->setSpacing(4);
    const auto toggleRow=[&](QComboBox* combo,const QList<std::tuple<IconType,QString,QString>>& items){
        auto* group=new QButtonGroup(m_filterBar);group->setExclusive(true);int index=0;
        for(const auto& [icon,text,tip]:items){auto* b=new QPushButton(text,m_filterBar);b->setProperty("keepIcon",true);b->setCheckable(true);b->setChecked(index==combo->currentIndex());b->setCursor(Qt::PointingHandCursor);b->setToolTip(tip);b->setAutoDefault(false);b->setIcon(VectorIcons::get(icon,16,"#94a3b8","#ffffff","#ffffff"));b->setIconSize(QSize(16,16));b->setStyleSheet(Design::buttons()+"QPushButton {padding:6px 10px;}");group->addButton(b,index++);filters->addWidget(b);}
        connect(group,&QButtonGroup::idClicked,combo,&QComboBox::setCurrentIndex);
    };
    toggleRow(m_type,{{IconType::Grid2x2,"Все","Все типы"},{IconType::TextFile,"Текст","Только текст"},{IconType::Image,"Фото","Только изображения"}});
    filters->addSpacing(10);
    toggleRow(m_group,{{IconType::SortDate,"Дата","Группировать по дате"},{IconType::SortType,"Тип","Группировать по типу"},{IconType::Lines,"Список","Без группировки"}});
    filters->addStretch();
    m_retentionPanel=new QWidget(this);m_retentionPanel->setObjectName("clipboardRetention");
    auto* retentionLayout=new QVBoxLayout(m_retentionPanel);retentionLayout->setContentsMargins(10,8,10,8);retentionLayout->setSpacing(6);
    auto* retentionRow=new QHBoxLayout;retentionRow->addWidget(new QLabel("Хранить до",m_retentionPanel));
    m_retentionCount=new QSlider(Qt::Horizontal,m_retentionPanel);m_retentionCount->setObjectName("clipboardRetentionCount");m_retentionCount->setRange(50,500);m_retentionCount->setPageStep(50);m_retentionCount->setValue(history->maxEntries());m_retentionCount->setMinimumWidth(90);retentionRow->addWidget(m_retentionCount,2);
    auto* countLabel=new QLabel(QString("%1 записей").arg(m_retentionCount->value()),m_retentionPanel);countLabel->setObjectName("clipboardRetentionCountValue");countLabel->setMinimumWidth(80);retentionRow->addWidget(countLabel);
    retentionRow->addSpacing(14);retentionRow->addWidget(new QLabel("Срок",m_retentionPanel));m_retentionDays=new QSlider(Qt::Horizontal,m_retentionPanel);m_retentionDays->setObjectName("clipboardRetentionDays");m_retentionDays->setRange(1,7);m_retentionDays->setValue(history->maxDays());m_retentionDays->setMinimumWidth(90);retentionRow->addWidget(m_retentionDays,1);
    auto* daysLabel=new QLabel(QString("%1 дн.").arg(m_retentionDays->value()),m_retentionPanel);daysLabel->setObjectName("clipboardRetentionDaysValue");daysLabel->setMinimumWidth(46);retentionRow->addWidget(daysLabel);
    connect(m_retentionCount,&QSlider::valueChanged,this,[countLabel](int value){countLabel->setText(QString("%1 записей").arg(value));});
    connect(m_retentionDays,&QSlider::valueChanged,this,[daysLabel](int value){daysLabel->setText(QString("%1 дн.").arg(value));});
    retentionLayout->addLayout(retentionRow);auto* retentionNote=new QLabel("Старые записи удаляются автоматически. Закреплённые сохраняются, даже если превышен лимит.",m_retentionPanel);retentionNote->setWordWrap(true);retentionLayout->addWidget(retentionNote);
    // Explorer folder menu verb, handled by the small launcher exe next to PromptModifier2.exe.
    const auto pasteLauncher=QDir(QCoreApplication::applicationDirPath()).filePath(ClipboardHubTool::PasteAsFileMenu::LauncherName);
    auto* explorerMenu=new QCheckBox("Команды Clipboard HUB в меню папки Проводника",m_retentionPanel);explorerMenu->setObjectName("clipboardExplorerPasteMenu");
    explorerMenu->setToolTip("Добавляет «Вставить как файл» и «Переместить сюда последний файл». Отметьте снова, чтобы обновить меню старой версии.");
    explorerMenu->setEnabled(QFileInfo::exists(pasteLauncher));
    explorerMenu->setChecked(ClipboardHubTool::PasteAsFileMenu::isRegistered(pasteLauncher)||ClipboardHubTool::PasteAsFileMenu::isCurrentPackageInstalled());
    retentionLayout->addWidget(explorerMenu);
    connect(explorerMenu,&QCheckBox::toggled,this,[this,explorerMenu,pasteLauncher](bool on) {
        namespace Menu=ClipboardHubTool::PasteAsFileMenu;
        const auto appDir=QFileInfo(pasteLauncher).absolutePath();
        const auto msix=QDir(appDir).filePath(Menu::PackageFileName);
        // Package install / removal takes a few seconds in PowerShell; keep the box locked meanwhile.
        const auto runPowerShell=[this,explorerMenu](const QStringList& arguments,std::function<void(bool,const QString&)> done) {
            explorerMenu->setEnabled(false);
            auto* process=new QProcess(this);
            connect(process,&QProcess::finished,this,[process,explorerMenu,done](int code,QProcess::ExitStatus status) {
                explorerMenu->setEnabled(true);
                const auto error=QString::fromLocal8Bit(process->readAllStandardError()).trimmed();
                process->deleteLater();
                done(status==QProcess::NormalExit&&code==0,error);
            });
            process->start("powershell.exe",arguments);
        };
        if(!on) {
            QString error;
            if(!Menu::unregisterMenu(&error))m_status->setText(error);
            if(!Menu::isPackageInstalled()){showToast("Команды Clipboard HUB убраны из меню Проводника");return;}
            runPowerShell(Menu::removePackageArguments(),[this](bool ok,const QString& error) {
                if(ok)showToast("Команды Clipboard HUB убраны из меню Проводника");
                else m_status->setText("Не удалось удалить пакет меню Windows 11: "+error);
            });
            return;
        }
        QString error;
        if(!QFileInfo::exists(msix)) {
            if(!Menu::registerMenu(pasteLauncher,&error)){const QSignalBlocker block(explorerMenu);explorerMenu->setChecked(false);m_status->setText(error);return;}
            showToast("Команды Clipboard HUB добавлены в классическое меню Проводника");
            return;
        }
        runPowerShell(Menu::installPackageArguments(msix,appDir),[this,explorerMenu,pasteLauncher,appDir](bool ok,const QString& installError) {
            QString error;
            if(ok) {
                Menu::unregisterMenu(&error);
                showToast("Команды Clipboard HUB добавлены в меню Проводника Windows 11");
                return;
            }
            // Usually the signing certificate is not trusted yet: keep the classic item meanwhile.
            if(!Menu::registerMenu(pasteLauncher,&error)){const QSignalBlocker block(explorerMenu);explorerMenu->setChecked(false);}
            const auto cer=QDir::toNativeSeparators(QDir(appDir).filePath("PromptModifierExplorerMenu.cer"));
            m_status->setText("Пункт добавлен только в классическое меню (Shift + правый клик). Пакет Windows 11 не установился: "+installError.section('\n',0,1)
                +"\nЕсли сертификат не доверен, один раз от администратора: Import-Certificate -FilePath \""+cer+"\" -CertStoreLocation Cert:\\LocalMachine\\TrustedPeople");
        });
    });
    auto* retentionActions=new QHBoxLayout;retentionActions->addStretch();
    auto* applyRetention=new QPushButton("Применить",m_retentionPanel);applyRetention->setObjectName("clipboardRetentionApply");retentionActions->addWidget(applyRetention);
    auto* clearHistory=new QPushButton("Очистить историю",m_retentionPanel);clearHistory->setObjectName("clipboardClearAll");retentionActions->addWidget(clearHistory);
    retentionLayout->addLayout(retentionActions);body->addWidget(m_retentionPanel);
    connect(applyRetention,&QPushButton::clicked,this,[this]{if(!m_history->setRetention(m_retentionCount->value(),m_retentionDays->value()))m_status->setText(m_history->error());});
    connect(clearHistory,&QPushButton::clicked,this,[this]{if(QMessageBox::question(this,"Очистить всю историю?","Удалить всю историю Clipboard, включая закреплённые записи и сохранённые изображения?")==QMessageBox::Yes && !m_history->clear())m_status->setText(m_history->error());});
    connect(history,&Services::ClipboardHistory::retentionChanged,this,[this]{m_retentionCount->setValue(m_history->maxEntries());m_retentionDays->setValue(m_history->maxDays());});
    auto* split=new QSplitter(this);m_split=split;auto* left=new QWidget(split);auto* leftLayout=new QVBoxLayout(left);leftLayout->setContentsMargins(0,0,6,0);leftLayout->setSpacing(6);leftLayout->addWidget(m_search);leftLayout->addWidget(m_filterBar);m_list=new QTreeWidget(left);leftLayout->addWidget(m_list,1);m_list->setObjectName("clipboardHistoryList");m_list->setHeaderLabels({"Время","Содержимое","Действия"});m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);m_list->setIconSize({76,60});m_list->header()->setStretchLastSection(false);m_list->header()->setSectionsMovable(false);m_list->header()->setMinimumSectionSize(24);m_list->setColumnWidth(0,118);m_list->setColumnWidth(2,116);
    auto* detail=new QWidget(split);m_detail=detail;auto* detailLayout=new QVBoxLayout(detail);detailLayout->setContentsMargins(0,0,0,0);
    m_detailTabs=new QTabWidget(detail);m_detailTabs->setObjectName("clipboardDetailTabs");detailLayout->addWidget(m_detailTabs);
    auto* previewPage=new QWidget(m_detailTabs);auto* previewLayout=new QVBoxLayout(previewPage);
    m_text=new QPlainTextEdit(previewPage);m_text->setReadOnly(true);m_text->setObjectName("clipboardTextPreview");previewLayout->addWidget(m_text);
    m_image=new QLabel(previewPage);m_image->setAlignment(Qt::AlignCenter);m_image->setMinimumSize(240,240);previewLayout->addWidget(m_image);
    // Copy the entry shown in the preview (text or image) back to the system clipboard.
    m_previewCopy=new QPushButton("Копировать",previewPage);m_previewCopy->setObjectName("clipboardPreviewCopy");m_previewCopy->setProperty("keepIcon",true);m_previewCopy->setStyleSheet(Design::buttons());m_previewCopy->setMinimumHeight(38);m_previewCopy->setCursor(Qt::PointingHandCursor);
    m_previewCopy->setIcon(VectorIcons::get(IconType::Copy,18,"#b8d2f0","#ffffff","#ffffff"));m_previewCopy->setIconSize(QSize(18,18));
    previewLayout->addWidget(m_previewCopy,0,Qt::AlignRight);
    connect(m_previewCopy,&QPushButton::clicked,this,[this]{const auto entry=selected();if(entry.isEmpty())return;const bool ok=m_history->restore(entry["id"].toString());m_status->setText(ok?"Запись скопирована в системный буфер":"Не удалось восстановить запись");showToast(ok?(entry["type"]=="image"?"Изображение скопировано в буфер обмена":"Текст скопирован в буфер обмена"):"Не удалось скопировать");});
    m_detailTabs->addTab(previewPage,"Предпросмотр");
    auto* libraryPage=new QWidget(m_detailTabs);auto* libraryLayout=new QVBoxLayout(libraryPage);
    m_promptSearch=new QLineEdit(libraryPage);m_promptSearch->setObjectName("clipboardPromptSearch");m_promptSearch->setPlaceholderText("Поиск папок и промптов…");libraryLayout->addWidget(m_promptSearch);
    m_prompts=new QTreeWidget(libraryPage);m_prompts->setObjectName("clipboardPromptLibrary");m_prompts->setHeaderHidden(true);m_prompts->setCursor(Qt::PointingHandCursor);libraryLayout->addWidget(m_prompts,3);
    m_promptText=new QPlainTextEdit(libraryPage);m_promptText->setObjectName("clipboardPromptPreview");m_promptText->setReadOnly(true);m_promptText->setPlaceholderText("Выберите промпт в библиотеке");libraryLayout->addWidget(m_promptText,2);
    m_promptCopy=new QPushButton("Скопировать промпт",libraryPage);m_promptCopy->setObjectName("clipboardPromptCopy");m_promptCopy->setCursor(Qt::PointingHandCursor);libraryLayout->addWidget(m_promptCopy);
    m_detailTabs->addTab(libraryPage,"Библиотека промптов");
    connect(m_promptSearch,&QLineEdit::textChanged,this,[this]{refreshPrompts();});
    connect(m_prompts,&QTreeWidget::itemSelectionChanged,this,[this]{selectPrompt();});
    connect(m_prompts,&QTreeWidget::itemDoubleClicked,this,[this](QTreeWidgetItem* item,int){if(!item->data(0,Qt::UserRole+1).toBool())copyPrompt();});
    connect(m_promptCopy,&QPushButton::clicked,this,[this]{copyPrompt();});
    connect(&Services::PromptLibrary::instance(),&Services::PromptLibrary::changed,this,[this]{if(m_loaded)refreshPrompts();});
    split->setStretchFactor(0,1);split->setStretchFactor(1,1);split->setChildrenCollapsible(false);body->addWidget(split,1);
    m_actions=new QWidget(left);auto* actions=new QHBoxLayout(m_actions);actions->setContentsMargins(0,0,0,0);
    auto action=[&](const QString& name,const QString& object,auto callback){auto* b=new QPushButton(name,this);b->setObjectName(object);actions->addWidget(b);connect(b,&QPushButton::clicked,this,callback);return b;};
    action("Скопировать","clipboardRestore",[this]{const auto item=selected();if(!item.isEmpty()){const bool ok=m_history->restore(item["id"].toString());m_status->setText(ok?"Запись скопирована в системный буфер":"Не удалось восстановить запись");showToast(ok?(item["type"]=="image"?"Изображение скопировано в буфер обмена":"Текст скопирован в буфер обмена"):"Не удалось скопировать");}});
    action("Сохранить…","clipboardExport",[this]{const auto entry=selected();if(entry.isEmpty())return;const bool image=entry["type"]=="image";const auto target=QFileDialog::getSaveFileName(this,"Сохранить оригинал",image?entry["file"].toString():"clipboard.txt");if(target.isEmpty())return;QSaveFile output(target);QByteArray bytes;if(image){QFile input(m_history->filePath(entry));if(!input.open(QIODevice::ReadOnly)){m_status->setText(input.errorString());return;}bytes=input.readAll();}else bytes=entry["text"].toString().toUtf8();if(!output.open(QIODevice::WriteOnly)||output.write(bytes)!=bytes.size()||!output.commit())m_status->setText("Ошибка сохранения");else m_status->setText("Оригинал сохранён");});
    action("Удалить выбранное","clipboardDelete",[this]{QStringList ids;for(auto* item:m_list->selectedItems())if(!item->data(0,Qt::UserRole).toString().isEmpty())ids.append(item->data(0,Qt::UserRole).toString());if(!ids.isEmpty() && QMessageBox::question(this,"Удалить записи?","Удалить выбранные записи и их сохранённые изображения из истории HUB?")==QMessageBox::Yes)m_history->remove(ids);});
    m_more=action("Показать ещё","clipboardMore",[this]{m_limit+=100;refresh();});leftLayout->addWidget(m_actions);m_status=new QLabel(left);m_status->setWordWrap(true);leftLayout->addWidget(m_status);
    for(const auto& [object,icon]:QList<std::pair<QString,IconType>>{{"clipboardRestore",IconType::Copy},{"clipboardExport",IconType::Save},{"clipboardDelete",IconType::TrashCan},{"clipboardMore",IconType::Plus}})
        if(auto* b=m_actions->findChild<QPushButton*>(object)){b->setProperty("keepIcon",true);b->setStyleSheet(Design::buttons());b->setMinimumHeight(38);if(icon==IconType::TrashCan)Design::role(b,"danger");b->setIcon(VectorIcons::get(icon,18,"#b8d2f0","#ffffff","#ffffff"));b->setIconSize(QSize(18,18));b->setCursor(Qt::PointingHandCursor);}
    connect(m_search,&QLineEdit::textChanged,this,[this]{m_limit=100;refresh();});connect(m_type,&QComboBox::currentIndexChanged,this,[this]{m_limit=100;refresh();});connect(m_group,&QComboBox::currentIndexChanged,this,[this]{refresh();});connect(m_list,&QTreeWidget::itemSelectionChanged,this,[this]{preview();});
    connect(m_list,&QTreeWidget::itemActivated,this,[this](QTreeWidgetItem* item,int){activateEntry(item);});
    connect(m_list,&QTreeWidget::itemClicked,this,[this](QTreeWidgetItem* item,int){activateEntry(item);});
    m_list->setItemDelegateForColumn(2,new RowActionsDelegate(m_list));m_list->setItemDelegateForColumn(0,new RowActionsDelegate(m_list));m_list->setMouseTracking(true);
    connect(m_list,&QTreeWidget::itemEntered,this,[this](QTreeWidgetItem* item,int){showRowActions(item);});
    m_loading=new QWidget(m_list);auto* loadingLayout=new QVBoxLayout(m_loading);loadingLayout->addStretch(1);
    loadingLayout->addWidget(new LoadingSpinner(m_loading),0,Qt::AlignHCenter);
    auto* loadingCaption=new QLabel("Загрузка истории…",m_loading);loadingCaption->setStyleSheet("color:#90abc7;font-size:12px;background:transparent;");
    loadingLayout->addWidget(loadingCaption,0,Qt::AlignHCenter);loadingLayout->addStretch(1);m_loading->hide();
    connect(m_list->verticalScrollBar(),&QScrollBar::valueChanged,this,[this](int value){if(m_compact && m_hasMore && value>0 && value>=m_list->verticalScrollBar()->maximum()){m_limit+=100;refresh();}});
    connect(history,&Services::ClipboardHistory::changed,this,[this]{if(isVisible())refresh();});connect(history,&Services::ClipboardHistory::failed,this,[this](const QString& error){m_status->setText(error);});Design::applyDialog(this);m_fullGeometry=geometry();setCompactMode(QSettings("PromptModifier2","PromptModifierApp").value("clipboard/compact_mode",false).toBool(),false);
}
void ClipboardHub::setCompactMode(bool compact,bool persist) {
    if(compact!=m_compact) {
        if(compact){m_fullMaximized=isMaximized();m_fullGeometry=m_fullMaximized?normalGeometry():geometry();if(isMaximized())showNormal();}
        else {m_miniGeometry=isMaximized()?normalGeometry():geometry();if(isMaximized())showNormal();}
    }
    const bool changed=compact!=m_compact;m_compact=compact;
    setProperty("compactClipboardHub",compact);m_compactToggle->setChecked(compact);m_compactToggle->setText(compact?QString():"Mini");m_compactToggle->setIcon(compact?VectorIcons::get(IconType::FullscreenBox,20,"#b4bdca","#b4bdca","#b4bdca"):QIcon());m_compactToggle->setFixedWidth(compact?HeaderAppearance::size():54);m_compactToggle->setToolTip(compact?"Полное окно HUB":"Мини HUB — компактный список");
    setWindowTitle(compact?"Clipboard HUB":"Clipboard HUB • Alt + Shift + V");
    m_search->setVisible(!compact);m_filterBar->setVisible(!compact);m_detail->setVisible(!compact);m_actions->setVisible(!compact);m_status->setVisible(!compact);m_retentionPanel->setVisible(!compact && m_settingsOpen);m_settingsToggle->setVisible(!compact);
    if (m_modes) {
        m_modes->setVisible(!compact);
        if (compact) m_modes->setCurrentIndex(0);
        setSorterMode(m_modes->currentIndex() == 1);
    }
    m_list->setHeaderHidden(compact);m_list->setColumnHidden(1,compact);m_list->setColumnHidden(2,compact);m_list->setRootIsDecorated(!compact);m_list->setIconSize(compact?QSize(52,40):QSize(76,60));
    m_list->setSelectionMode(compact?QAbstractItemView::SingleSelection:QAbstractItemView::ExtendedSelection);
    m_list->setCursor(Qt::PointingHandCursor);m_type->setCursor(Qt::PointingHandCursor);
    m_list->setStyleSheet(compact?"QTreeWidget::item {padding:6px 105px 6px 6px;border-bottom:1px solid #203148;} QTreeWidget::item:hover {background:#163e60;}":QString());
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(0,compact?QHeaderView::Stretch:QHeaderView::Fixed);
    m_list->header()->setSectionResizeMode(1,QHeaderView::Stretch);m_list->header()->setSectionResizeMode(2,QHeaderView::Fixed);
    if(!compact){m_list->setColumnWidth(0,118);m_list->setColumnWidth(2,148);}m_list->setMinimumWidth(compact?0:400);
    if(compact){setMinimumSize(320,300);if(changed)setGeometry(m_miniGeometry.isValid()?m_miniGeometry:QRect(pos(),QSize(420,540)));}
    else {setMinimumSize(720,480);if(changed){setGeometry(m_fullGeometry);if(m_fullMaximized)showMaximized();}}
    if(persist)QSettings("PromptModifier2","PromptModifierApp").setValue("clipboard/compact_mode",compact);
    refresh();
}
void ClipboardHub::setSorterMode(bool sorter) {
    m_pages->setCurrentIndex(sorter ? 1 : 0);
    m_settingsToggle->setVisible(!m_compact && !sorter);
    m_retentionPanel->setVisible(!m_compact && !sorter && m_settingsOpen);
}
void ClipboardHub::activateEntry(QTreeWidgetItem* item) {
    if(!item)return;const auto id=item->data(0,Qt::UserRole).toString();if(id.isEmpty())return;
    const bool copied=m_history->restore(id);m_status->setText(copied?"Запись скопирована в системный буфер":"Не удалось восстановить запись");
    const bool image=item->data(0,Qt::UserRole+1).toString()=="image";
    showToast(copied?(image?"Изображение скопировано в буфер обмена":"Текст скопирован в буфер обмена"):"Не удалось скопировать");
    if(!copied)m_list->setToolTip("Не удалось восстановить запись из истории");
}
void ClipboardHub::showToast(const QString& text) {
    auto* toast=findChild<QLabel*>("clipboardToast");
    if(!toast){toast=new QLabel(this);toast->setObjectName("clipboardToast");toast->setAlignment(Qt::AlignCenter);toast->setAttribute(Qt::WA_TransparentForMouseEvents);
        toast->setStyleSheet("background:#0d2a44;color:#e2ecfa;border:1px solid #38bdf8;border-radius:10px;padding:8px 16px;font-size:13px;font-weight:600;");}
    toast->setText(text);
    // Top of the window, under the title bar (the first item of the root layout).
    int top=8;
    if(layout()&&layout()->itemAt(0)&&layout()->itemAt(0)->widget())top=layout()->itemAt(0)->widget()->geometry().bottom()+8;
    toast->adjustSize();toast->move((width()-toast->width())/2,top);toast->show();toast->raise();
    const auto serial=toast->property("serial").toInt()+1;toast->setProperty("serial",serial);
    QPointer<QLabel> guard(toast);
    QTimer::singleShot(1600,toast,[guard,serial]{if(guard&&guard->property("serial").toInt()==serial)guard->hide();});
}
bool ClipboardHub::isAlwaysOnTop() const {return WindowPin::enabled(this);}
void ClipboardHub::setAlwaysOnTop(bool pinned,bool persist) {
    WindowPin::apply(this,pinned);m_pinToggle->setChecked(isAlwaysOnTop());
    if(persist)QSettings("PromptModifier2","PromptModifierApp").setValue("clipboard/always_on_top",isAlwaysOnTop());
}
// The frameless full window is resized through the system from any edge; the mini list keeps its fixed frame.
Qt::Edges ClipboardHub::edgesAt(const QPoint& global) const {
    if(m_compact || isMaximized() || isFullScreen())return {};
    const QPoint p=mapFromGlobal(global);const int border=6;Qt::Edges edges;
    if(p.x()<border)edges|=Qt::LeftEdge;if(p.x()>=width()-border)edges|=Qt::RightEdge;
    if(p.y()<border)edges|=Qt::TopEdge;if(p.y()>=height()-border)edges|=Qt::BottomEdge;
    return edges;
}
bool ClipboardHub::eventFilter(QObject* watched,QEvent* event){
    const auto type=event->type();
    if(m_list&&watched==m_list->viewport()) {
        const auto* mouse=static_cast<QMouseEvent*>(event);
        if(type==QEvent::MouseButtonPress&&mouse->button()==Qt::LeftButton) {
            m_dragStart=mouse->position().toPoint();m_dragIndex=m_list->indexAt(m_dragStart);
        } else if(type==QEvent::MouseMove&&(mouse->buttons()&Qt::LeftButton)&&m_dragIndex.isValid()
            &&(mouse->position().toPoint()-m_dragStart).manhattanLength()>=QApplication::startDragDistance()) {
            startEntryDrag();
            return true;
        } else if(type==QEvent::MouseButtonRelease)m_dragIndex=QPersistentModelIndex();
    }
    if((type==QEvent::MouseMove||type==QEvent::MouseButtonPress) && isVisible()){
        auto* widget=qobject_cast<QWidget*>(watched);
        if(widget && widget->window()==this){
            const auto* mouse=static_cast<QMouseEvent*>(event);const auto edges=edgesAt(mouse->globalPosition().toPoint());
            Qt::CursorShape shape=Qt::ArrowCursor;
            if(edges==(Qt::LeftEdge|Qt::TopEdge)||edges==(Qt::RightEdge|Qt::BottomEdge))shape=Qt::SizeFDiagCursor;
            else if(edges==(Qt::RightEdge|Qt::TopEdge)||edges==(Qt::LeftEdge|Qt::BottomEdge))shape=Qt::SizeBDiagCursor;
            else if(edges&(Qt::LeftEdge|Qt::RightEdge))shape=Qt::SizeHorCursor;
            else if(edges&(Qt::TopEdge|Qt::BottomEdge))shape=Qt::SizeVerCursor;
            if(edges){
                if(m_edgeCursor)QGuiApplication::changeOverrideCursor(QCursor(shape));else QGuiApplication::setOverrideCursor(QCursor(shape));
                m_edgeCursor=true;
                if(type==QEvent::MouseButtonPress && mouse->button()==Qt::LeftButton && windowHandle() && windowHandle()->startSystemResize(edges))return true;
            }else if(m_edgeCursor){QGuiApplication::restoreOverrideCursor();m_edgeCursor=false;}
        }
    }else if(type==QEvent::Leave && watched==this && m_edgeCursor){QGuiApplication::restoreOverrideCursor();m_edgeCursor=false;}
    return QDialog::eventFilter(watched,event);
}
void ClipboardHub::showEvent(QShowEvent* event){
    QDialog::showEvent(event);WindowPin::apply(this,isAlwaysOnTop());
#ifdef _WIN32
    // Own AppUserModelID: the hub gets a separate taskbar button with its own icon instead of grouping under the main app.
    using StoreForWindow=HRESULT(WINAPI*)(HWND,REFIID,void**);
    const auto storeForWindow=StoreForWindow(GetProcAddress(GetModuleHandleW(L"shell32.dll"),"SHGetPropertyStoreForWindow"));
    IPropertyStore* store=nullptr;
    if(storeForWindow&&SUCCEEDED(storeForWindow(HWND(winId()),__uuidof(IPropertyStore),reinterpret_cast<void**>(&store)))&&store) {
        static wchar_t appId[]=L"PromptModifier.ClipboardHub";
        const PROPERTYKEY key{{0x9F4C2855,0x9F79,0x4B39,{0xA8,0xD0,0xE1,0xD4,0x2D,0xE1,0xD5,0xF3}},5};
        PROPVARIANT value{};value.vt=VT_LPWSTR;value.pwszVal=appId;
        store->SetValue(key,value);
        // "Pin to taskbar" on this window creates a shortcut that starts the launcher exe.
        const auto launcher=QDir::toNativeSeparators(QDir(QCoreApplication::applicationDirPath()).filePath("PromptModifierClipboardHub.exe")).toStdWString();
        if(QFileInfo::exists(QString::fromStdWString(launcher))) {
            const auto setText=[store](DWORD id,std::wstring text) {
                const PROPERTYKEY relaunchKey{{0x9F4C2855,0x9F79,0x4B39,{0xA8,0xD0,0xE1,0xD4,0x2D,0xE1,0xD5,0xF3}},id};
                PROPVARIANT variant{};variant.vt=VT_LPWSTR;variant.pwszVal=text.data();
                store->SetValue(relaunchKey,variant);
            };
            setText(2,L"\""+launcher+L"\"");
            setText(3,launcher+L",0");
            setText(4,L"Clipboard HUB");
        }
        store->Commit();store->Release();
    }
#endif
    if(m_loaded){refresh();refreshPrompts();return;}
    // First open: the window frame paints with a spinner, the history list fills on the next frames.
    m_loading->setGeometry(m_list->rect());m_loading->show();m_loading->raise();
    QTimer::singleShot(60,this,[this]{m_loaded=true;refresh();refreshPrompts();m_loading->hide();});
}
void ClipboardHub::showRowActions(QTreeWidgetItem* item) {
    if(item==m_actionItem)return;
    const int column=m_compact?0:2;
    if(m_actionItem){m_list->removeItemWidget(m_actionItem,m_actionColumn);m_actionItem=nullptr;}
    m_actionColumn=column;
    if(!item)return;const auto id=item->data(0,Qt::UserRole).toString();if(id.isEmpty())return;
    QJsonObject entry;for(const auto& value:m_history->entries())if(value.toObject()["id"]==id){entry=value.toObject();break;}
    if(entry.isEmpty())return;const auto type=entry["type"].toString();
    auto* row=new QWidget(m_list);auto* buttons=new QHBoxLayout(row);buttons->setContentsMargins(0,0,4,0);buttons->setSpacing(3);buttons->addStretch();row->setProperty("tooltipPlacement","Top");
    if(m_compact) {
        // Mini list: image -> to canvas, text -> copy; close (delete) sits on the right.
        auto miniButton=[&](IconType icon,const char* object,const QString& tooltip){auto* b=new QPushButton(row);b->setObjectName(object);b->setProperty("designIconOnly",true);Design::iconButton(b,icon,28);b->setToolTip(tooltip);b->setAccessibleName(tooltip);b->setCursor(Qt::PointingHandCursor);b->setStyleSheet("QPushButton {background:#142438;border:0;border-radius:8px;} QPushButton:hover {background:#1d6a9c;}");buttons->addWidget(b);return b;};
        if(type=="image") {
            if(onSendToCanvas){auto* toCanvas=miniButton(IconType::Image,"clipboardEntryToCanvas","На холст (Image Viewer)");connect(toCanvas,&QPushButton::clicked,this,[this,path=m_history->filePath(entry)]{onSendToCanvas(path);m_status->setText("Изображение добавлено на холст");});}
        } else {
            auto* copy=miniButton(IconType::Copy,"clipboardEntryCopy","Скопировать в буфер Windows");
            connect(copy,&QPushButton::clicked,this,[this,item]{activateEntry(item);}); // copies and shows the toast
        }
        const bool pinnedMini=entry["pinned"].toBool();
        auto* pinMini=miniButton(IconType::PushPin,"clipboardEntryPin",pinnedMini?"Открепить запись":"Закрепить запись");
        pinMini->setCheckable(true);pinMini->setChecked(pinnedMini);pinMini->setIcon(VectorIcons::get(IconType::PushPin,14,"#9abbdc","#00d2ff","#00d2ff"));
        pinMini->setStyleSheet(pinnedMini?"QPushButton {background:#007dbd;border:0;border-radius:8px;} QPushButton:hover {background:#1d8fd0;}":"QPushButton {background:#142438;border:0;border-radius:8px;} QPushButton:hover {background:#1d6a9c;}");
        connect(pinMini,&QPushButton::clicked,this,[this,id](bool checked){QTimer::singleShot(0,this,[this,id,checked]{m_history->setPinned(id,checked);});});
        auto* close=miniButton(IconType::WinClose,"clipboardEntryClose","Закрыть");close->setStyleSheet("QPushButton {background:#142438;border:0;border-radius:8px;} QPushButton:hover {background:#b4232f;}");
        connect(close,&QPushButton::clicked,this,[this,id]{QTimer::singleShot(0,this,[this,id]{m_history->remove({id});});});
        m_list->setItemWidget(item,0,row);m_actionItem=item;
        return;
    }
    const bool pinned=entry["pinned"].toBool();
    auto button=[&](IconType icon,const char* object,const QString& tooltip){auto* b=new QPushButton(row);b->setObjectName(object);b->setProperty("entryId",id);b->setProperty("designIconOnly",true);Design::iconButton(b,icon,28);b->setToolTip(tooltip);b->setAccessibleName(tooltip);buttons->addWidget(b);return b;};
    auto* copy=button(IconType::Copy,"clipboardEntryCopy","Скопировать в буфер Windows");connect(copy,&QPushButton::clicked,this,[this,id,type]{const bool ok=m_history->restore(id);m_status->setText(ok?"Запись скопирована в системный буфер":"Не удалось скопировать запись");showToast(ok?(type=="image"?"Изображение скопировано в буфер обмена":"Текст скопирован в буфер обмена"):"Не удалось скопировать");});
    if(type=="image" && onSendToCanvas) {
        auto* toCanvas=button(IconType::Image,"clipboardEntryToCanvas","На холст (Image Viewer)");
        connect(toCanvas,&QPushButton::clicked,this,[this,path=m_history->filePath(entry)]{onSendToCanvas(path);m_status->setText("Изображение добавлено на холст");});
    }
    if(type=="text") {
        auto* add=button(IconType::PromptDoc,"clipboardEntryAddPrompt","Добавить в библиотеку");
        const auto content=entry["text"].toString();add->setEnabled(!content.trimmed().isEmpty());
        connect(add,&QPushButton::clicked,this,[this,content]{addPromptToLibrary(content);});
    }
    auto* pin=button(IconType::PushPin,"clipboardEntryPin",pinned?"Открепить запись":"Закрепить запись");pin->setCheckable(true);pin->setChecked(pinned);pin->setIcon(VectorIcons::get(IconType::PushPin,14,"#9abbdc","#00d2ff","#00d2ff"));
    connect(pin,&QPushButton::clicked,this,[this,id](bool checked){QTimer::singleShot(0,this,[this,id,checked]{m_history->setPinned(id,checked);});});
    auto* remove=button(IconType::TrashCan,"clipboardEntryDelete","Удалить запись");Design::role(remove,"danger");
    connect(remove,&QPushButton::clicked,this,[this,id]{QTimer::singleShot(0,this,[this,id]{m_history->remove({id});});});
    m_list->setItemWidget(item,2,row);m_actionItem=item;
}
QString ClipboardHub::dragFile(const QJsonObject& entry) const {
    const auto id=entry["id"].toString();if(id.isEmpty())return {};
    QDir root(QDir::temp().filePath("PromptModifier2/ClipboardDrag"));
    // Leftovers of earlier drags: drop targets copy the file during the drop, a day is plenty.
    for(const auto& old:root.entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot))
        if(old.lastModified().secsTo(QDateTime::currentDateTime())>86400)QDir(old.absoluteFilePath()).removeRecursively();
    // One folder per entry keeps the readable name unique.
    if(!root.mkpath(id))return {};const QDir dir(root.filePath(id));
    const auto time=QDateTime::fromString(entry["timestamp"].toString(),Qt::ISODateWithMs).toLocalTime();
    const auto base="Clipboard "+(time.isValid()?time:QDateTime::currentDateTime()).toString("yyyy-MM-dd HH-mm-ss");
    if(entry["type"]=="image") {
        const auto source=m_history->filePath(entry);if(!QFileInfo::exists(source))return {};
        const auto target=dir.filePath(base+"."+(QFileInfo(source).suffix().isEmpty()?QString("png"):QFileInfo(source).suffix().toLower()));
        if(!QFileInfo::exists(target)&&!QFile::copy(source,target))return {};
        return target;
    }
    const auto text=entry["text"].toString();if(text.isEmpty())return {};
    // A lone link becomes an Internet shortcut, like "Вставить как файл" in Explorer.
    const auto trimmed=text.trimmed();const QUrl url(trimmed,QUrl::StrictMode);const auto scheme=url.scheme().toLower();
    const bool link=!trimmed.contains(QRegularExpression("\\s"))&&url.isValid()&&!url.host().isEmpty()&&(scheme=="http"||scheme=="https"||scheme=="ftp");
    const auto target=dir.filePath(base+(link?".url":".txt"));
    QSaveFile file(target);if(!file.open(QIODevice::WriteOnly))return {};
    file.write(link?"[InternetShortcut]\r\nURL="+url.toEncoded()+"\r\n":text.toUtf8());
    return file.commit()?target:QString();
}
void ClipboardHub::startEntryDrag() {
    auto* pressed=m_list->itemFromIndex(m_dragIndex.sibling(m_dragIndex.row(),0));m_dragIndex=QPersistentModelIndex();
    if(!pressed||pressed->data(0,Qt::UserRole).toString().isEmpty())return;
    // Pressed on a selected row: carry the whole selection, otherwise just that row.
    QSet<QString> ids;if(pressed->isSelected())for(auto* item:m_list->selectedItems())ids<<item->data(0,Qt::UserRole).toString();
    ids<<pressed->data(0,Qt::UserRole).toString();ids.remove(QString());
    QList<QUrl> urls;QStringList texts;
    for(const auto& value:m_history->entries()) {
        const auto entry=value.toObject();if(!ids.contains(entry["id"].toString()))continue;
        const auto path=dragFile(entry);if(!path.isEmpty())urls<<QUrl::fromLocalFile(path);
        if(entry["type"]=="text")texts<<entry["text"].toString();
    }
    if(urls.isEmpty()){m_status->setText("Не удалось подготовить файл для перетаскивания");return;}
    auto* mime=new QMimeData;mime->setUrls(urls);
    // Text fields (browsers, editors) take the text itself; Explorer and the canvas take the files.
    if(!texts.isEmpty())mime->setText(texts.join("\n"));
    auto* drag=new QDrag(m_list);drag->setMimeData(mime);
    const auto icon=pressed->icon(m_compact?0:1);if(!icon.isNull())drag->setPixmap(icon.pixmap(m_list->iconSize()));
    drag->exec(Qt::CopyAction,Qt::CopyAction);
}
QJsonObject ClipboardHub::selected() const {auto* item=m_list->currentItem();if(!item)return {};const auto id=item->data(0,Qt::UserRole).toString();for(const auto& value:m_history->entries())if(value.toObject()["id"]==id)return value.toObject();return {};}
void ClipboardHub::refresh() {
    if(!m_loaded)return;
    const auto previous=selected()["id"].toString();const int scroll=m_list->verticalScrollBar()->value();const QSignalBlocker scrollBlock(m_list->verticalScrollBar());const QSignalBlocker block(m_list);m_list->clear();m_actionItem=nullptr;QMap<QString,QTreeWidgetItem*> groups;QTreeWidgetItem* first=nullptr;int total=0,shown=0;const auto entries=m_history->entries();
    QList<QJsonObject> ordered;for(bool pinned:{true,false})for(int i=entries.size()-1;i>=0;--i)if(entries[i].toObject()["pinned"].toBool()==pinned)ordered.append(entries[i].toObject());
    for(const auto& entry:ordered){const auto type=entry["type"].toString();const auto text=type=="text"?entry["text"].toString():QString("Изображение %1 × %2").arg(entry["width"].toInt()).arg(entry["height"].toInt())+(m_compact?QString():QString(" • %1").arg(entry["file"].toString()));if(!m_type->currentData().toString().isEmpty() && m_type->currentData()!=type)continue;if(!m_compact && !text.contains(m_search->text(),Qt::CaseInsensitive))continue;++total;if(shown>=m_limit)continue;++shown;
        const auto time=QDateTime::fromString(entry["timestamp"].toString(),Qt::ISODateWithMs).toLocalTime();const auto key=m_compact?QString():entry["pinned"].toBool()?QStringLiteral("Закреплённые"):m_group->currentIndex()==0?time.date().toString("dd.MM.yyyy"):m_group->currentIndex()==1?(type=="text"?"Текст":"Изображения"):QString();QTreeWidgetItem* item;
        if(key.isEmpty()){item=new QTreeWidgetItem(m_list);}else {if(!groups.contains(key)){groups[key]=new QTreeWidgetItem(m_list,{key});groups[key]->setFirstColumnSpanned(true);auto headingFont=groups[key]->font(0);headingFont.setBold(true);groups[key]->setFont(0,headingFont);groups[key]->setForeground(0,QColor("#b9d8f5"));groups[key]->setToolTip(0,key);groups[key]->setFlags(groups[key]->flags()&~Qt::ItemIsSelectable);groups[key]->setExpanded(true);}item=new QTreeWidgetItem(groups[key]);}
        if(!first)first=item;const int contentColumn=m_compact?0:1;item->setText(contentColumn,text.left(180).replace('\n',' '));if(!m_compact)item->setText(0,time.toString("HH:mm:ss"));item->setData(0,Qt::UserRole,entry["id"].toString());item->setData(0,Qt::UserRole+1,type);if(m_compact)item->setData(0,Qt::UserRole+3,QString(type=="image"?(onSendToCanvas?"v":""):"c")+(entry["pinned"].toBool()?"P":"p")+"x");item->setToolTip(contentColumn,type=="text"?text.left(2000):text);
        // Thumbnails and the text glyph are decoded once and reused by later refreshes.
        const QSize box(m_compact?52:76,m_compact?40:60);const auto cacheKey=(type=="image"?entry["id"].toString():QStringLiteral("text"))+(m_compact?"|mini":"|full");
        auto cached=m_thumbs.constFind(cacheKey);
        if(cached==m_thumbs.cend()){QIcon icon;if(type=="image"){QImageReader reader(m_history->filePath(entry));reader.setScaledSize(reader.size().scaled(box,Qt::KeepAspectRatio));icon=thumbnailInBox(QPixmap::fromImage(reader.read()),box);}else icon=smoothGlyph(IconType::TextFile,box,20,"#9ad8ff");cached=m_thumbs.insert(cacheKey,icon);}
        item->setIcon(contentColumn,cached.value());if(entry["id"]==previous)m_list->setCurrentItem(item);
        if(!m_compact)item->setData(2,Qt::UserRole,QString("c")+(type=="image"&&onSendToCanvas?"v":"")+(type=="text"?(entry["text"].toString().trimmed().isEmpty()?"A":"a"):"")+(entry["pinned"].toBool()?"P":"p")+"d");
    }
    if(!m_list->currentItem() && first)m_list->setCurrentItem(first);
    m_list->verticalScrollBar()->setValue(scroll);m_hasMore=shown<total;
    m_more->setVisible(m_hasMore);m_status->setText(m_history->error().isEmpty()?QString("Показано %1 из %2 • Всего записей: %3 • История сохраняется на диске").arg(shown).arg(total).arg(entries.size()):m_history->error());preview();
}
void ClipboardHub::preview(){if(m_compact)return;const auto entry=selected();const bool image=entry["type"]=="image";if(m_previewCopy)m_previewCopy->setVisible(!entry.isEmpty());m_text->setVisible(!image);m_image->setVisible(image);m_text->setPlainText(entry["text"].toString());if(image){QImageReader reader(m_history->filePath(entry));reader.setScaledSize(reader.size().scaled(420,460,Qt::KeepAspectRatio));m_image->setPixmap(QPixmap::fromImage(reader.read()));}}
void ClipboardHub::addPromptToLibrary(const QString& text) {
    if(text.trimmed().isEmpty())return;
    auto& library=Services::PromptLibrary::instance();QString folder;
    for(const auto& item:library.children())if(item.folder&&item.name.compare("Clipboard hub",Qt::CaseInsensitive)==0){folder=item.id;break;}
    if(folder.isEmpty())folder=library.add("Clipboard hub",{},{},true);
    if(folder.isEmpty()){m_status->setText(library.error());return;}
    const auto name=text.simplified().left(60);
    if(library.add(name,text,folder).isEmpty())m_status->setText(library.error());
    else m_status->setText("Промпт добавлен в библиотеку: Clipboard hub");
}
void ClipboardHub::refreshPrompts() {
    const auto current=m_prompts->currentItem()?m_prompts->currentItem()->data(0,Qt::UserRole).toString():QString();
    QSet<QString> expanded;for(QTreeWidgetItemIterator it(m_prompts);*it;++it)if((*it)->isExpanded())expanded.insert((*it)->data(0,Qt::UserRole).toString());
    const QSignalBlocker block(m_prompts);m_prompts->clear();const auto query=m_promptSearch->text().trimmed();
    std::function<bool(QString,QTreeWidgetItem*,bool)> append=[&](QString parent,QTreeWidgetItem* branch,bool matchedParent) {
        bool visible=false;
        for(const auto& entry:Services::PromptLibrary::instance().children(parent)) {
            // This tab lists textual prompts and folders, rather than binary catalog assets.
            if(!entry.folder && !entry.details["filePath"].toString().isEmpty())continue;
            auto* row=branch?new QTreeWidgetItem(branch):new QTreeWidgetItem(m_prompts);
            row->setText(0,entry.name);row->setData(0,Qt::UserRole,entry.id);row->setData(0,Qt::UserRole+1,entry.folder);
            row->setIcon(0,VectorIcons::get(entry.folder?IconType::Folder:IconType::TextFile,18,"#9ad8ff"));row->setToolTip(0,entry.folder?entry.name:entry.content.left(2000));
            const bool match=query.isEmpty() || matchedParent || entry.name.contains(query,Qt::CaseInsensitive) || (!entry.folder && entry.content.contains(query,Qt::CaseInsensitive));
            const bool childMatch=entry.folder?append(entry.id,row,match):false;
            row->setHidden(!match && !childMatch);visible|=match || childMatch;
            if(entry.folder)row->setExpanded(!query.isEmpty() || expanded.contains(entry.id));
            if(entry.id==current && !row->isHidden())m_prompts->setCurrentItem(row);
        }
        return visible;
    };
    append({},nullptr,false);selectPrompt();
}
void ClipboardHub::selectPrompt() {
    m_promptText->clear();m_promptCopy->setEnabled(false);auto* row=m_prompts->currentItem();if(!row || row->isHidden() || row->data(0,Qt::UserRole+1).toBool())return;
    for(const auto& entry:Services::PromptLibrary::instance().items())if(entry.id==row->data(0,Qt::UserRole).toString()){m_promptText->setPlainText(entry.content);m_promptCopy->setEnabled(!entry.content.isEmpty());return;}
}
void ClipboardHub::copyPrompt() {
    if(!m_promptCopy->isEnabled())return;QApplication::clipboard()->setText(m_promptText->toPlainText());m_status->setText("Промпт скопирован в буфер Windows");showToast("Промпт скопирован в буфер обмена");
}
}
