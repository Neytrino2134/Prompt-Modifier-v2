#include "CatalogModal.h"
#include "DialogChrome.h"
#ifdef _WIN32
#include <windows.h>
#include <windowsx.h>
#endif
#include <QtMath>
#include <QStandardPaths>
#include <QImageReader>
#include <QDesktopServices>
#include <QUrl>
#include <QGroupBox>
#include <QScrollArea>
#include <QSplitter>
#include <QPainterPath>
#include <QPainter>
#include <QRegion>
#include <QResizeEvent>
#include <QJsonArray>
#include <QJsonDocument>

namespace UI {
namespace {
// The border sits above the header/content so their backgrounds cannot erase
// the arcs of the thin rounded outline.
class CatalogWindowOutline final : public QWidget {
public:
    explicit CatalogWindowOutline(QWidget* parent) : QWidget(parent) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setFocusPolicy(Qt::NoFocus);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#304962"), 1));
        painter.setBrush(Qt::NoBrush);
        const QRectF frame=QRectF(rect()).adjusted(0.5,0.5,-0.5,-0.5);
        const double radius=window()->isMaximized()?0.0:Design::windowRadius-.5;
        painter.drawRoundedRect(frame,radius,radius);
    }
};
}


CatalogModal::CatalogModal(QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("Catalog & Preset Library");
    setMinimumSize(850, 580);
    resize(920, 620);
    setModal(true);

    setStyleSheet(Design::content());
    setupUi();
    Design::applyDialog(this);
    setStyleSheet(styleSheet()+"QDialog#CatalogModal {border:0;} #CatalogBody {background:#0d1725;} "
        // No outlines on sub-windows: panels are told apart by a slightly different background tone.
        "QTabWidget::pane {border:1px solid #304962; background:#101c2c; border-radius:10px; top:0px;} "
        "#catalogFolderTree, #catalogContents {border:0; border-radius:8px; background:#15263b;} "
        "#catalogFolderTree QHeaderView::section, #catalogContents QHeaderView::section {border:0; background:#1b3049; color:#c6d8ee; padding:8px 10px; font-weight:600;} "
        "#catalogFolderTree QHeaderView, #catalogContents QHeaderView {border:0; background:#1b3049;} "
        "#CatalogPreview {background:#101c2c; border:1px solid #304962; border-radius:10px;} "
        "#CatalogPreview QLabel {border:0; background:transparent;} "
        "#CatalogSnippet {background:#15263b; border:0; border-radius:8px; padding:10px; color:#e2e8f0; font-family:monospace; font-size:11px;}");
    populatePresets();
    m_windowOutline = new CatalogWindowOutline(this);
    m_windowOutline->show();
    updateWindowShape();
}

void CatalogModal::setupUi() {
    setObjectName("CatalogModal");
    setWindowFlag(Qt::FramelessWindowHint);


    // Only the content has padding; the title and the thin outer frame join.
    auto* windowLayout = new QVBoxLayout(this);
    windowLayout->setContentsMargins(1, 1, 1, 1);
    windowLayout->setSpacing(0);
    windowLayout->addWidget(new DialogTitleBar(this));
    auto* body = new QWidget(this);
    body->setObjectName("CatalogBody");
    auto* rootLayout = new QVBoxLayout(body);
    rootLayout->setContentsMargins(16, 14, 16, 10);
    rootLayout->setSpacing(14);
    windowLayout->addWidget(body, 1);

    // Header Search Bar
    auto* topRow = new QHBoxLayout();
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText("Search presets, prompt modifiers, character cards, workflows...");
    m_searchEdit->addAction(VectorIcons::get(IconType::Search, 16, "#7d8b9d", "#7d8b9d", "#7d8b9d"), QLineEdit::LeadingPosition);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &CatalogModal::onSearchTextChanged);
    topRow->addWidget(m_searchEdit);
    rootLayout->addLayout(topRow);

    // Splitter: Tabs on Left, Details on Right
    auto* splitter = new QSplitter(Qt::Horizontal, this);

    auto* tabContainer = new QWidget(splitter);
    auto* tabLayout = new QVBoxLayout(tabContainer);
    tabLayout->setContentsMargins(0,0,0,0);
    tabLayout->setSpacing(8);
    m_tabWidget = new QTabWidget(tabContainer);

    const QStringList categories={"prompts","groups","characters","sequences"};
    const QStringList titles={"Prompt Library","Workflow Groups","Character Studio","Sequences & Anim"};
    const QVector<Canvas::NodeKind> kinds={Canvas::NodeKind::TextInput,Canvas::NodeKind::ImageEditor,Canvas::NodeKind::CharacterCard,Canvas::NodeKind::ImageSequenceGenerator};
    for(int index=0;index<categories.size();++index) {
        auto* library=index==0?&Services::PromptLibrary::instance():index==1?&Services::PromptLibrary::workflowGroups():new Services::PromptLibrary(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/catalog-"+categories[index]+".json",this,false);
        m_libraries.append(library);
        auto* page=new CatalogExplorerPage(*library,titles[index],QJsonObject{{"nodeKind",int(kinds[index])}},this);page->setObjectName("catalogPage_"+categories[index]);m_pages.append(page);
        page->selected=[this,category=categories[index]](const Services::PromptLibraryItem& item){m_hasSelection=false;m_addBtn->setEnabled(false);m_openFile->setEnabled(false);if(item.folder){m_previewTitle->setText(item.name);m_previewDesc->setText("Папка каталога — откройте двойным щелчком");m_previewSnippet->clear();return;}selectEntry(entryFor(item,category));};
        page->locationChanged=[this]{m_hasSelection=false;m_addBtn->setEnabled(false);m_openFile->setEnabled(false);if(!m_searchEdit->text().isEmpty())m_searchEdit->clear();};
        page->addToCanvas=[this,category=categories[index]](const Services::PromptLibraryItem& item){if(!item.folder)emit spawnPresetRequested(entryFor(item,category));};
        page->activated=[this,category=categories[index]](const Services::PromptLibraryItem& item){selectEntry(entryFor(item,category));onAddClicked();};
        connect(library,&Services::PromptLibrary::changed,this,[this]{m_hasSelection=false;if(m_addBtn)m_addBtn->setEnabled(false);if(m_openFile)m_openFile->setEnabled(false);});
        m_tabWidget->addTab(page,titles[index]);
    }
    connect(m_tabWidget,&QTabWidget::currentChanged,this,[this]{m_hasSelection=false;m_addBtn->setEnabled(false);m_openFile->setEnabled(false);m_previewTitle->setText("Select an Item");m_previewSnippet->clear();});

    // The tab strip spans the whole window width, above both the explorer and the preview.
    rootLayout->insertWidget(1,createTabNavigation(m_tabWidget,body));
    tabLayout->addWidget(m_tabWidget,1);
    splitter->addWidget(tabContainer);

    // Right Preview Panel
    auto* previewContainer = new QWidget(splitter);
    previewContainer->setObjectName("CatalogPreview");
    previewContainer->setAttribute(Qt::WA_StyledBackground, true);
    auto* prevLayout = new QVBoxLayout(previewContainer);
    prevLayout->setSpacing(10);

    m_previewTitle = new QLabel("Select an Item", previewContainer);
    m_previewTitle->setStyleSheet("font-size: 16px; font-weight: bold; color: #38bdf8;");
    m_previewTitle->setWordWrap(true);
    prevLayout->addWidget(m_previewTitle);

    m_previewDesc = new QLabel("Select any preset or workflow from the catalog to view details and add to canvas.", previewContainer);
    m_previewDesc->setStyleSheet("color: #94a3b8; font-size: 12px; line-height: 1.4;");
    m_previewDesc->setWordWrap(true);
    prevLayout->addWidget(m_previewDesc);

    auto* snipTitle = new QLabel("Prompt Snippet / Configuration:", previewContainer);
    snipTitle->setStyleSheet("font-size: 11px; font-weight: bold; color: #f59e0b; margin-top: 10px;");
    prevLayout->addWidget(snipTitle);

    m_previewSnippet = new QPlainTextEdit(previewContainer);
    m_previewSnippet->setReadOnly(true);
    m_previewSnippet->setObjectName("CatalogSnippet");
    prevLayout->addWidget(m_previewSnippet, 1);
    auto* openFile=new QPushButton("Открыть файл",previewContainer);m_openFile=openFile;openFile->setEnabled(false);prevLayout->addWidget(openFile);
    connect(openFile,&QPushButton::clicked,this,[this]{if(m_hasSelection && !m_selectedEntry.filePath.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(m_selectedEntry.filePath));});

    splitter->addWidget(previewContainer);
    // Explorer : preview = 3 : 1, in the initial layout and when the window is resized.
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(10);
    previewContainer->setMinimumWidth(200);
    m_splitter = splitter;

    rootLayout->addWidget(splitter, 1);

    auto iconAction=[](QPushButton* button,IconType icon,const QString& tip){button->setProperty("designIconOnly",true);Design::iconButton(button,icon,38);button->setToolTip(tip);button->setAccessibleName(tip);};
    iconAction(openFile,IconType::Folder,"Открыть файл");
    // Bottom Action Buttons
    auto* bottomRow = new QHBoxLayout();
    // One labelled button sized to its text, on the right; the window is closed from its title bar.
    bottomRow->addStretch();
    m_addBtn = new QPushButton("Добавить на холст", this);
    m_addBtn->setObjectName("addBtn");
    m_addBtn->setProperty("i18nKeepText", true);
    m_addBtn->setIcon(VectorIcons::get(IconType::Plus, 18, "#e6f6ff", "#ffffff", "#ffffff"));
    m_addBtn->setIconSize(QSize(18, 18));
    m_addBtn->setMinimumHeight(40);
    m_addBtn->setAutoDefault(false);
    m_addBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    Design::role(m_addBtn, "primary");
    m_addBtn->setEnabled(false);
    connect(m_addBtn, &QPushButton::clicked, this, &CatalogModal::onAddClicked);
    m_addBtn->setFixedSize(m_addBtn->fontMetrics().horizontalAdvance(m_addBtn->text()) + 18 + 8 + 48, 40);
    bottomRow->addWidget(m_addBtn);

    bottomRow->addWidget(new QSizeGrip(body), 0, Qt::AlignBottom);
    rootLayout->addLayout(bottomRow);
    for (auto* button : findChildren<QAbstractButton*>())
        button->setCursor(Qt::PointingHandCursor);
}

void CatalogModal::updateWindowShape() {
    if (m_windowOutline) {
        m_windowOutline->setGeometry(rect());
        m_windowOutline->raise();
        m_windowOutline->update();
    }
    if (isMaximized()) { clearMask(); return; }
    QPainterPath outline;
    outline.addRoundedRect(QRectF(rect()), Design::windowRadius, Design::windowRadius);
    setMask(QRegion(outline.toFillPolygon().toPolygon()));
}
void CatalogModal::resizeEvent(QResizeEvent* event) {
    QDialog::resizeEvent(event);
    updateWindowShape();
}
void CatalogModal::showEvent(QShowEvent* event) {
    QDialog::showEvent(event);
    if (m_splitter && !m_splitterSized) {
        m_splitterSized = true;
        const int total = m_splitter->width() - m_splitter->handleWidth();
        m_splitter->setSizes({total * 3 / 4, total - total * 3 / 4});
    }
}
bool CatalogModal::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
#ifdef _WIN32
    // Frameless popup: give Windows resize edges and run the sizing loop ourselves (same model as the image viewer).
    if (eventType == "windows_generic_MSG") {
        auto* msg = static_cast<MSG*>(message);
        if (msg->message == WM_GETMINMAXINFO) {
            auto* info = reinterpret_cast<MINMAXINFO*>(msg->lParam);
            const qreal scale = devicePixelRatioF();
            info->ptMinTrackSize.x = LONG(minimumWidth() * scale);
            info->ptMinTrackSize.y = LONG(minimumHeight() * scale);
            *result = 0;
            return true;
        }
        if (msg->message == WM_NCHITTEST && !isMaximized()) {
            RECT frame{};
            GetWindowRect(msg->hwnd, &frame);
            const qreal scale = devicePixelRatioF();
            const QPoint local(qFloor((GET_X_LPARAM(msg->lParam) - frame.left) / scale),
                               qFloor((GET_Y_LPARAM(msg->lParam) - frame.top) / scale));
            const int edge = 8, corner = 18;
            const bool nearLeft = local.x() < corner, nearRight = local.x() >= width() - corner,
                       nearTop = local.y() < corner, nearBottom = local.y() >= height() - corner;
            const bool left = local.x() < edge, right = local.x() >= width() - edge,
                       top = local.y() < edge, bottom = local.y() >= height() - edge;
            if ((top && nearLeft) || (left && nearTop)) { *result = HTTOPLEFT; return true; }
            if ((top && nearRight) || (right && nearTop)) { *result = HTTOPRIGHT; return true; }
            if ((bottom && nearLeft) || (left && nearBottom)) { *result = HTBOTTOMLEFT; return true; }
            if ((bottom && nearRight) || (right && nearBottom)) { *result = HTBOTTOMRIGHT; return true; }
            if (left) { *result = HTLEFT; return true; }
            if (right) { *result = HTRIGHT; return true; }
            if (top) { *result = HTTOP; return true; }
            if (bottom) { *result = HTBOTTOM; return true; }
        }
        if (msg->message == WM_SETCURSOR && LOWORD(msg->lParam) >= HTLEFT && LOWORD(msg->lParam) <= HTBOTTOMRIGHT) {
            LPCWSTR shape = IDC_SIZEWE;
            switch (LOWORD(msg->lParam)) {
            case HTTOP: case HTBOTTOM: shape = IDC_SIZENS; break;
            case HTTOPLEFT: case HTBOTTOMRIGHT: shape = IDC_SIZENWSE; break;
            case HTTOPRIGHT: case HTBOTTOMLEFT: shape = IDC_SIZENESW; break;
            default: break;
            }
            SetCursor(LoadCursorW(nullptr, shape));
            *result = TRUE;
            return true;
        }
        if (msg->message == WM_NCLBUTTONDOWN && msg->wParam >= HTLEFT && msg->wParam <= HTBOTTOMRIGHT) {
            SendMessageW(msg->hwnd, WM_SYSCOMMAND, SC_SIZE | WPARAM(msg->wParam - HTLEFT + 1), msg->lParam);
            *result = 0;
            return true;
        }
    }
#endif
    return QDialog::nativeEvent(eventType, message, result);
}
void CatalogModal::changeEvent(QEvent* event) {
    QDialog::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) updateWindowShape();
}

void CatalogModal::populatePresets() {
    m_entries.clear();

    // 1. Prompt Library Presets
    m_entries.push_back({"p_cinematic", "Cinematic 8k Photorealism", "prompts", "Hyper-detailed cinematic lighting with 85mm lens f/1.4 depth of field", "hyperrealistic, 8k resolution, cinematic lighting, 85mm lens, photorealistic reflections, octane render, masterpiece, intricate detail", Canvas::NodeKind::TextInput, "🎬"});
    m_entries.push_back({"p_cyberpunk", "Neon Cyberpunk Aesthetic", "prompts", "Futuristic neon rain streets, glowing holograms, reflections and chrome", "cyberpunk city, neon rain reflections, glowing holographic signs, high tech low life, dark atmosphere, volumetric fog", Canvas::NodeKind::TextInput, "🌃"});
    m_entries.push_back({"p_anime", "Makoto Shinkai Anime Style", "prompts", "Vibrant anime sky, fluffy cloudscapes, painterly soft lighting", "makoto shinkai style, vibrant anime illustration, lush cloudscapes, gorgeous golden hour backlight, painterly, masterpiece", Canvas::NodeKind::TextInput, "🎨"});
    m_entries.push_back({"p_dark_fantasy", "Dark Gothic Fantasy", "prompts", "Atmospheric grimdark gothic mood with ominous mist and ancient stone", "dark fantasy, gothic cathedral ruins, ethereal moonlight, ominous fog, dark atmospheric masterpiece, oil painting texture", Canvas::NodeKind::TextInput, "🏰"});
    m_entries.push_back({"p_analog_35mm", "Vintage 35mm Film Grain", "prompts", "Analog film texture, nostalgic Kodachrome color palette", "35mm film photograph, subtle grain, vintage color grade, nostalgic mood, natural sunlight, kodak portra 400", Canvas::NodeKind::TextInput, "📷"});

    // 2. Workflow Groups
    m_entries.push_back({"g_ai_editor", "AI Inpainting & Outpainting Workflow", "groups", "Full dual-slot inpainting pipeline with base image and mask brush", "Dual-slot Image Editor connected with Text Prompt and Image Output for targeted generative inpainting.", Canvas::NodeKind::ImageEditor, "⚡"});
    m_entries.push_back({"g_char_studio", "Consistent Character Studio Sheet", "groups", "Character Card -> Analyzer -> 4-angle consistent generator pipeline", "Full character studio graph with name, traits, visual analyzer, and multi-pose generator.", Canvas::NodeKind::CharacterCard, "👤"});
    m_entries.push_back({"g_video_flow", "Motion Video Prompt Pipeline", "groups", "Prompt Processor -> Video Processor -> Video Output generator", "Full video prompt graph with camera motions, speed controls, and format rendering.", Canvas::NodeKind::VideoOutput, "🎥"});

    // 3. Characters
    m_entries.push_back({"c_cyber_samurai", "Cyber Samurai Jin", "characters", "Cybernetic ronin warrior with glowing katana and neon ocular implant", "Name: Jin, Age: 28, Role: Cyber Ronin, Appearance: Sleek carbon fiber armor, glowing cyan visor, dual plasma blades.", Canvas::NodeKind::CharacterCard, "⚔️"});
    m_entries.push_back({"c_astro_pilot", "Captain Elena Vance", "characters", "Starship captain in tactical spacesuit with helmet reflections", "Name: Elena Vance, Role: Deep Space Explorer, Appearance: White & gold EVA flight suit, determined expression.", Canvas::NodeKind::CharacterCard, "🚀"});
    m_entries.push_back({"c_mage_elven", "Archmage Lyra", "characters", "High elf sorceress with crystalline staff and arcane runes", "Name: Lyra, Role: Arcane Sorceress, Appearance: Silver hair, glowing violet eyes, embroidered velvet robes.", Canvas::NodeKind::CharacterCard, "✨"});

    // 4. Sequences
    m_entries.push_back({"s_day_night", "Day to Night Timelapse Sequence", "sequences", "4-frame progressive lighting shift from sunrise to starry night", "Frame 1: Dawn golden hour -> Frame 2: Bright noon -> Frame 3: Purple sunset -> Frame 4: Midnight starry sky.", Canvas::NodeKind::ImageSequenceGenerator, "🌅"});
    m_entries.push_back({"s_action_combo", "Martial Arts Strike Sequence", "sequences", "3-frame fast dynamic martial arts attack animation", "Frame 1: Windup stance -> Frame 2: High speed kick impact -> Frame 3: Recovery landing pose.", Canvas::NodeKind::ImageSequenceGenerator, "🥋"});

    const QStringList categories={"prompts","groups","characters","sequences"};
    for(int index=0;index<m_libraries.size();++index) {
        QVector<Services::PromptLibraryItem> presets;
        for(const auto& entry:m_entries)if(entry.category==categories[index])presets.append({"catalog-"+entry.id,{},entry.title,entry.promptSnippet,false,QJsonObject{{"nodeKind",int(entry.defaultKind)},{"description",entry.description},{"icon",entry.icon}}});
        if(!m_libraries[index]->initializeCatalog(presets))m_previewDesc->setText(m_libraries[index]->error());
    }
    onSearchTextChanged("");
}

CatalogEntry CatalogModal::entryFromJson(const QJsonObject& object) {
    const auto details=object["details"].toObject();
    CatalogEntry entry{{},object["name"].toString(),{},details["description"].toString(),object["content"].toString(),Canvas::NodeKind::TextInput,details["icon"].toString()};
    if(details.contains("nodeKind"))entry.defaultKind=static_cast<Canvas::NodeKind>(details["nodeKind"].toInt());
    entry.filePath=details["filePath"].toString();
    if(!entry.filePath.isEmpty())entry.defaultKind=QImageReader(entry.filePath).canRead()?Canvas::NodeKind::ImageInput:Canvas::NodeKind::Note;
    entry.workflowGroup=details["workflowGroup"].toBool();
    return entry;
}
CatalogEntry CatalogModal::entryFor(const Services::PromptLibraryItem& item,const QString& category) const {
    CatalogEntry entry{item.id,item.name,category,item.details["description"].toString(),item.content,Canvas::NodeKind::TextInput,item.details["icon"].toString()};
    if(item.details.contains("nodeKind"))entry.defaultKind=static_cast<Canvas::NodeKind>(item.details["nodeKind"].toInt());
    entry.filePath=item.details["filePath"].toString();
    if(!entry.filePath.isEmpty())entry.defaultKind=QImageReader(entry.filePath).canRead()?Canvas::NodeKind::ImageInput:Canvas::NodeKind::Note;
    entry.workflowGroup=item.details["workflowGroup"].toBool();
    return entry;
}
void CatalogModal::selectEntry(const CatalogEntry& entry) {
    m_selectedEntry=entry;m_hasSelection=true;m_previewTitle->setText(entry.title);m_previewDesc->setText(entry.description);m_previewSnippet->setPlainText(entry.filePath.isEmpty()?entry.promptSnippet:entry.filePath);m_addBtn->setEnabled(true);m_openFile->setEnabled(!entry.filePath.isEmpty());
    if(entry.workflowGroup) { // the payload is canvas JSON: list its nodes instead
        const auto root=QJsonDocument::fromJson(entry.promptSnippet.toUtf8()).object();
        QStringList lines;for(const auto& value:root["entities"].toArray())lines<<"• "+value.toObject()["title"].toString();
        lines<<""<<QString("%1 connections").arg(root["connections"].toArray().size());
        m_previewSnippet->setPlainText(lines.join('\n'));
    }
}
void CatalogModal::onSearchTextChanged(const QString& query) {
    m_hasSelection=false;if(m_addBtn)m_addBtn->setEnabled(false);if(m_openFile)m_openFile->setEnabled(false);
    for(auto* page:m_pages)page->setSearch(query);
}

void CatalogModal::onAddClicked() {
    if (m_hasSelection) {
        emit spawnPresetRequested(m_selectedEntry);
        accept();
    }
}

} // namespace UI
