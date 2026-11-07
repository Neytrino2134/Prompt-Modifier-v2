#include "QuickSearchOverlay.h"
#include "../canvas/CanvasWidget.h"
#include "Localization.h"
#include "VectorIcons.h"
#include <QGraphicsDropShadowEffect>
#include <QKeyEvent>
#include <QApplication>
#include <QScreen>
#include <QStyledItemDelegate>
#include <QPainter>
#include <QMouseEvent>
#include <QTextLayout>
#include <QCache>
#include <QSignalBlocker>
#include <cmath>
#include <algorithm>

namespace UI {
namespace {
// Use the same wrapped layout for measuring and painting, including long words.
qreal wrappedText(const QString& text, const QFont& font, int width,
                  QPainter* painter = nullptr, const QPointF& origin = {}) {
    // Backdrop paints must not shape and wrap every title/description again.
    // Entries, fonts and width are stable; Qt owns the cached glyph layouts.
    static QCache<QString,QTextLayout> cache(128);
    const QString key=font.toString()+QString::number(width)+QChar(0x1f)+text;
    auto* layout=cache.object(key);
    if (!layout) {
        layout=new QTextLayout(text,font);
        layout->setCacheEnabled(true);
        QTextOption option;
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout->setTextOption(option);
        qreal y=0;
        layout->beginLayout();
        while (true) {
            auto line=layout->createLine(); if (!line.isValid()) break;
            line.setLineWidth(std::max(1,width)); line.setPosition({0,y}); y+=line.height();
        }
        layout->endLayout(); cache.insert(key,layout);
    }
    const auto last=layout->lineCount()>0 ? layout->lineAt(layout->lineCount()-1) : QTextLine();
    const qreal height=last.isValid() ? last.y()+last.height() : 0;
    if (painter) layout->draw(painter,origin);
    return height;
}

constexpr int kTitleInset=26;

// Same flat outline icons as the node panel (BottomNodeDock).
IconType nodeIcon(Canvas::NodeKind kind) {
    using K=Canvas::NodeKind;
    if (static_cast<int>(kind)==kNodelessTextKind) return IconType::LetterT;
    switch (kind) {
    case K::ImageEditor: case K::PoseCreator: return IconType::Camera;
    case K::TextInput: return IconType::LetterT;
    case K::ImageViewer: case K::DataReader: return IconType::Eye;
    case K::ImageInput: case K::ImageOutput: case K::IconConverter: return IconType::Image;
    case K::PromptProcessor: case K::PromptSequenceEditor: case K::ImageSequenceGenerator: case K::ComfyWorkflow:
    case K::BatchPrepare: case K::ScriptGenerator: return IconType::Stack;
    case K::MediaViewer: case K::VideoOutput: case K::VideoEditor: return IconType::VideoPlay;
    case K::CharacterCard: case K::GeminiChat: case K::CharacterAnalyzer: return IconType::LetterA;
    case K::CharacterGenerator: return IconType::User;
    case K::ImageAnalyzer: return IconType::CropPen;
    case K::Translator: case K::RerouteDot: return IconType::MoreDots;
    case K::VideoPromptProcessor: return IconType::FilmReel;
    case K::ThreeDGenerator: case K::ThreeDViewer: return IconType::Cube3D;
    case K::DataProtection: return IconType::Gamepad;
    case K::ScriptViewer: return IconType::Document;
    case K::Note: return IconType::PromptDoc;
    default: return IconType::Document;
    }
}

class SearchCardDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QRect card=option.rect.adjusted(2,2,-2,-2);
        const bool selected=option.state.testFlag(QStyle::State_Selected);
        const bool hovered=option.state.testFlag(QStyle::State_MouseOver);
        painter->setPen(Qt::NoPen);
        painter->setBrush(selected ? QColor(0,150,199,215) : hovered ? QColor(255,255,255,32) : QColor(255,255,255,16));
        painter->drawRoundedRect(card,6,6);
        const QRect text=card.adjusted(10,6,-10,-6);
        painter->setClipRect(text,Qt::IntersectClip);
        QFont titleFont=option.font;
        titleFont.setBold(true);
        painter->setPen(selected ? QColor("#ffffff") : QColor("#dce8f5"));
        const int inset=kTitleInset;
        const int lineHeight=QFontMetrics(titleFont).height();
        painter->drawPixmap(text.x(),text.y()+(lineHeight-18)/2,
            VectorIcons::getPixmap(static_cast<IconType>(index.data(Qt::UserRole+3).toInt()),18,selected?"#ffffff":"#dce8f5"));
        const auto titleHeight=wrappedText(index.data(Qt::UserRole+1).toString(),titleFont,text.width()-inset,painter,{qreal(text.x()+inset),qreal(text.y())});
        painter->setPen(selected ? QColor("#e0f2fe") : QColor("#94a3b8"));
        wrappedText(index.data(Qt::UserRole+2).toString(),option.font,text.width(),painter,
                    {qreal(text.x()),text.y()+titleHeight+3});
        painter->restore(); // No native focus rectangle or item outline.
    }
    QSize sizeHint(const QStyleOptionViewItem& option,const QModelIndex& index) const override {
        const auto* list=qobject_cast<const QListWidget*>(parent());
        const int width=list ? list->viewport()->width() : option.rect.width();
        const int textWidth=std::max(1,width-24);
        QFont titleFont=option.font; titleFont.setBold(true);
        const qreal height=wrappedText(index.data(Qt::UserRole+1).toString(),titleFont,textWidth-kTitleInset)
                         +wrappedText(index.data(Qt::UserRole+2).toString(),option.font,textWidth)+19;
        return {width,int(std::ceil(height))};
    }
};
}


QuickSearchOverlay::QuickSearchOverlay(QWidget* parent)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedSize(320,480);

    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(10, 10, 10, 10);

    auto container = new GlassPanel(this, 12.0f);
    container->setProperty("testPanelGlass", true); // Same GPU material as menus and the test glass panel.
    container->setObjectName("searchContainer");
    container->setStyleSheet(
        "#searchContainer {"
        "  background: transparent;"
        "  border: none;"
        "  border-radius: 12px;"
        "}"
    );

    auto shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(32);
    shadow->setColor(QColor(0, 0, 0, 180));
    shadow->setOffset(0, 8);
    if (auto* canvas = parent ? parent->findChild<CanvasWidget*>() : nullptr) {
        delete shadow;
        canvas->applyGlassSurface(container, 12.0f);
    } else container->setGraphicsEffect(shadow);

    auto containerLayout = new QVBoxLayout(container);
    containerLayout->setContentsMargins(12, 12, 12, 12);
    containerLayout->setSpacing(8);

    // Header & Search input
    auto headerLabel = new QLabel(I18n::text("Quick Search"), container);
    m_dragHeader = headerLabel;
    headerLabel->setObjectName("quickSearchDragHeader");
    headerLabel->setCursor(Qt::OpenHandCursor);
    headerLabel->installEventFilter(this);
    headerLabel->setMinimumHeight(30);
    // Matches the draggable popup menu title (PopupMotion::prepareMenu).
    headerLabel->setStyleSheet("QLabel {background:transparent;color:#a6c9f0;font-weight:600;padding:4px 10px;border-bottom:1px solid #304962;}");
    containerLayout->addWidget(headerLabel);

    m_searchEdit = new QLineEdit(container);
    m_searchEdit->setPlaceholderText("Search nodes...");
    m_searchEdit->setStyleSheet(
        "QLineEdit {"
        "  background: rgba(10, 15, 26, 0.75);"
        "  color: #f1f5f9;"
        "  border: none;"
        "  border-radius: 6px;"
        "  padding: 8px 12px;"
        "  font-size: 13px;"
        "}"
        "QLineEdit:focus {"
        "  border: 1px solid #38bdf8;"
        "  background: rgba(15, 23, 42, 0.90);"
        "}"
    );
    containerLayout->addWidget(m_searchEdit);

    // Node List
    m_listWidget = new QListWidget(container);
    m_listWidget->setStyleSheet("QListWidget { background: transparent; border: none; color: #cbd5e1; font-size: 12px; }");
    m_listWidget->setObjectName("quickSearchResults");
    m_listWidget->setItemDelegate(new SearchCardDelegate(m_listWidget));
    m_listWidget->setViewMode(QListView::ListMode);
    m_listWidget->setFlow(QListView::TopToBottom);
    m_listWidget->setWrapping(false);
    m_listWidget->setMovement(QListView::Static);
    m_listWidget->setResizeMode(QListView::Adjust);
    m_listWidget->setSelectionMode(QAbstractItemView::SingleSelection);
    m_listWidget->setMouseTracking(true);
    m_listWidget->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_listWidget->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_listWidget->setSpacing(0);
    containerLayout->addWidget(m_listWidget);

    auto tipLabel = new QLabel("Press ↑ / ↓ to navigate, Enter to spawn, Esc to cancel", container);
    tipLabel->setStyleSheet("color: #64748b; font-size: 10px; font-style: italic;");
    tipLabel->setAlignment(Qt::AlignCenter);
    tipLabel->setWordWrap(true);
    containerLayout->addWidget(tipLabel);

    mainLayout->addWidget(container);

    populateEntries();

    connect(m_searchEdit, &QLineEdit::textChanged, this, &QuickSearchOverlay::onFilterChanged);
    connect(m_listWidget, &QListWidget::itemActivated, this, &QuickSearchOverlay::onItemActivated);
    connect(m_listWidget, &QListWidget::itemClicked, this, &QuickSearchOverlay::onItemActivated);

    m_searchEdit->installEventFilter(this);
}

void QuickSearchOverlay::populateEntries() {
    m_entries = {
        { Canvas::NodeKind::ImageEditor, "AI Image Editor", "AI & Core", "Dual-slot inpainting, outpainting, generation canvas", "🎨" },
        { Canvas::NodeKind::TextInput, "Text Prompt Input", "Input", "Multi-line prompt editor with token analysis", "✍️" },
        { Canvas::NodeKind::ImageViewer, "Image Viewer", "Input", "Display source image with output port", "🖼️" },
        { Canvas::NodeKind::ImageInput, "Image File Input", "Input", "Upload or paste reference images & EXIF viewer", "📥" },
        { Canvas::NodeKind::PromptProcessor, "Prompt Enhancer", "Processing", "Gemini-powered prompt modifier and style tags", "✨" },
        { Canvas::NodeKind::ImageOutput, "Image Output", "Output", "High-res Imagen 3 generator & gallery exporter", "💾" },
        { Canvas::NodeKind::MediaViewer, "Media Viewer", "Output", "Pan-and-zoom media viewer with comparison slider", "👁️" },
        { Canvas::NodeKind::CharacterCard, "Character Studio", "Character", "Multi-trait character sheet & avatar manager", "👤" },
        { Canvas::NodeKind::CharacterGenerator, "Character Sheet Gen", "Character", "Multi-angle consistent character views", "👥" },
        { Canvas::NodeKind::CharacterAnalyzer, "Character Analyzer", "Character", "Vision AI trait and palette extraction", "🔍" },
        { Canvas::NodeKind::PoseCreator, "2D Pose Skeletal Rig", "Character", "Interactive OpenPose mannequin joints editor", "🕺" },
        { Canvas::NodeKind::ImageAnalyzer, "Vision Image Analyzer", "Processing", "Deep multimodal analysis & prompt reverse-engineer", "🔬" },
        { Canvas::NodeKind::Translator, "Multi-Lang Translator", "Processing", "AI prompt translator with terminology preservation", "🌐" },
        { Canvas::NodeKind::GeminiChat, "Gemini AI Chat", "AI & Chat", "Conversational AI assistant with chat branch logs", "💬" },
        { Canvas::NodeKind::PromptSequenceEditor, "Prompt Matrix", "Processing", "Batch prompt template and seed variation matrix", "📊" },
        { Canvas::NodeKind::ImageSequenceGenerator, "Storyboard Sequencer", "AI & Video", "Multi-frame sequence and GIF/APNG generator", "🎞️" },
        { Canvas::NodeKind::VideoPromptProcessor, "Video Director Prompt", "AI & Video", "Structured camera motion and lighting prompts", "🎬" },
        { Canvas::NodeKind::VideoOutput, "Video Output Player", "AI & Video", "Video frame player, downloader and inspector", "📽️" },
        { Canvas::NodeKind::VideoEditor, "Multi-Track Timeline", "AI & Video", "Clip trimmer, audio waveform & transitions", "✂️" },
        { Canvas::NodeKind::ThreeDGenerator, "3D Mesh Generator", "3D & Tools", "Text/Image to 3D via Tripo3D API & glTF viewer", "🧊" },
        { Canvas::NodeKind::ThreeDViewer, "3D Model Viewer", "3D & Tools", "Interactive GLB/glTF 3D viewport with orbit controls and snapshot", "📦" },
        { Canvas::NodeKind::BatchPrepare, "Batch Prepare", "3D & Tools", "Batch 3D View Preparation, Multi-angle Slicing & Tripo Dispatch", "🗂️" },
        { Canvas::NodeKind::IconConverter, "Icon Converter", "3D & Tools", "Build a multi-size .ico: own image per size or generated from one", "🖼️" },
        { Canvas::NodeKind::ComfyWorkflow, "ComfyUI Workflow", "ComfyUI & Local", "Execute local ComfyUI workflow JSON with custom parameter bindings", "⚡" },
        { Canvas::NodeKind::DataReader, "Data Reader", "General", "Display text, images, or image batches received through its input", "👁️" },
        { Canvas::NodeKind::DataProtection, "Mini Games / Lounge", "Games (deferred)", "React DataProtection node is a mini-games wrapper; functionality not migrated", "🛡️" },
        { Canvas::NodeKind::ScriptGenerator, "Screenplay Writer", "AI & Chat", "Automated movie script and shot breakdown generator", "📜" },
        { Canvas::NodeKind::ScriptViewer, "Screenplay Reader", "AI & Chat", "Formatted script viewer with shot generator triggers", "📖" },
        { Canvas::NodeKind::Note, "Sticky Markdown Note", "3D & Tools", "Rich Markdown canvas documentation and annotations", "📝" },
        { static_cast<Canvas::NodeKind>(kNodelessTextKind), "Text Frame (no node)", "General", "Plain bordered text box on the canvas: resize, copy, embed into a Text node", "🔤" },
        { Canvas::NodeKind::RerouteDot, "Reroute Junction", "3D & Tools", "Compact wire routing dot with direction flip", "🔘" }
    };

    renderFilteredList();
}

void QuickSearchOverlay::renderFilteredList() {
    m_listWidget->setUpdatesEnabled(false);
    m_listWidget->clear();
    QString filter = m_searchEdit->text().trimmed().toLower();

    for (const auto& entry : m_entries) {
        if (filter.isEmpty() ||
            entry.title.toLower().contains(filter) ||
            entry.category.toLower().contains(filter) ||
            entry.description.toLower().contains(filter)) {

            auto item = new QListWidgetItem();
            item->setText(QString("%1  %2\n   [%3] - %4")
                              .arg(entry.icon, entry.title, entry.category, entry.description));
            item->setData(Qt::UserRole+1,entry.title);
            item->setData(Qt::UserRole+3,static_cast<int>(nodeIcon(entry.kind)));
            item->setData(Qt::UserRole+2,"[" + entry.category + "] · " + entry.description);
            item->setToolTip(entry.title + "\n[" + entry.category + "] " + entry.description);
            item->setData(Qt::UserRole, static_cast<int>(entry.kind));
            m_listWidget->addItem(item);
        }
    }

    fitResultsToScreen();
    if (m_listWidget->count() > 0) {
        m_listWidget->setCurrentRow(0);
    }
    m_listWidget->setUpdatesEnabled(true);
}

void QuickSearchOverlay::onFilterChanged(const QString& /*text*/) {
    renderFilteredList();
}

void QuickSearchOverlay::onItemActivated(QListWidgetItem* item) {
    if (!item) return;
    int kindInt = item->data(Qt::UserRole).toInt();
    emit nodeSelected(static_cast<Canvas::NodeKind>(kindInt), m_targetWorldPos);
    close();
}

void QuickSearchOverlay::showAt(const QPoint& screenPos, const Canvas::Point2D& worldPos) {
    m_targetWorldPos = worldPos;
    m_availableGeometry = (QApplication::screenAt(screenPos) ? QApplication::screenAt(screenPos) : QApplication::primaryScreen())->availableGeometry();
    { const QSignalBlocker blocked(m_searchEdit); m_searchEdit->clear(); }
    renderFilteredList();

    // Adjust position to stay on screen
    QScreen* screen = QApplication::screenAt(screenPos);
    QRect screenGeom = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);

    // Keep the title at the invocation point and open the results below the cursor.
    constexpr int titleInset = 37; // Window margin + container padding + half the title row.
    int x = screenPos.x() - width() / 2;
    int y = screenPos.y() - titleInset;

    if (x + width() > screenGeom.right()) x = screenGeom.right() - width() - 10;
    if (y + height() > screenGeom.bottom()) y = screenGeom.bottom() - height() - 10;
    if (x < screenGeom.left()) x = screenGeom.left() + 10;
    if (y < screenGeom.top()) y = screenGeom.top() + 10;

    move(x, y);
    show();
    m_searchEdit->setFocus();
}

void QuickSearchOverlay::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        close();
    } else {
        QWidget::keyPressEvent(event);
    }
}

void QuickSearchOverlay::fitResultsToScreen() {
    if (m_availableGeometry.isEmpty()) m_availableGeometry=QApplication::primaryScreen()->availableGeometry();
    setFixedSize(320,480);
    layout()->activate();
    m_listWidget->setGridSize(QSize());
    m_listWidget->doItemsLayout();
    if (isVisible()) move(std::clamp(x(),m_availableGeometry.left(),std::max(m_availableGeometry.left(),m_availableGeometry.right()-width()+1)),
                          std::clamp(y(),m_availableGeometry.top(),std::max(m_availableGeometry.top(),m_availableGeometry.bottom()-height()+1)));
}

bool QuickSearchOverlay::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_dragHeader) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* mouse=static_cast<QMouseEvent*>(event);
            if (mouse->button()==Qt::LeftButton) {
                m_dragging=true;
                m_dragOffset=mouse->globalPosition().toPoint()-pos();
                m_dragHeader->setCursor(Qt::ClosedHandCursor);
                return true;
            }
        } else if (event->type()==QEvent::MouseMove && m_dragging) {
            const QPoint target=static_cast<QMouseEvent*>(event)->globalPosition().toPoint()-m_dragOffset;
            move(std::clamp(target.x(),m_availableGeometry.left(),std::max(m_availableGeometry.left(),m_availableGeometry.right()-width()+1)),
                 std::clamp(target.y(),m_availableGeometry.top(),std::max(m_availableGeometry.top(),m_availableGeometry.bottom()-height()+1)));
            return true;
        } else if (event->type()==QEvent::MouseButtonRelease && m_dragging) {
            m_dragging=false;
            m_dragHeader->setCursor(Qt::OpenHandCursor);
            return true;
        }
    }
    if (watched == m_searchEdit && event->type() == QEvent::KeyPress) {
        auto keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Down) {
            int row = m_listWidget->currentRow();
            if (row < m_listWidget->count() - 1) {
                m_listWidget->setCurrentRow(row + 1);
            }
            return true;
        } else if (keyEvent->key() == Qt::Key_Up) {
            int row = m_listWidget->currentRow();
            if (row > 0) {
                m_listWidget->setCurrentRow(row - 1);
            }
            return true;
        } else if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) {
            if (m_listWidget->currentItem()) {
                onItemActivated(m_listWidget->currentItem());
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace UI
