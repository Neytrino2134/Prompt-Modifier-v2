#include "QuickSearchOverlay.h"
#include <QGraphicsDropShadowEffect>
#include <QKeyEvent>
#include <QApplication>
#include <QScreen>

namespace UI {

QuickSearchOverlay::QuickSearchOverlay(QWidget* parent)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedSize(360, 420);

    auto mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(10, 10, 10, 10);

    auto container = new QWidget(this);
    container->setObjectName("searchContainer");
    container->setStyleSheet(
        "#searchContainer {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(20, 30, 48, 0.96), stop:1 rgba(10, 16, 30, 0.96));"
        "  border: 1px solid rgba(255, 255, 255, 0.16);"
        "  border-radius: 12px;"
        "}"
    );

    auto shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(32);
    shadow->setColor(QColor(0, 0, 0, 180));
    shadow->setOffset(0, 8);
    container->setGraphicsEffect(shadow);

    auto containerLayout = new QVBoxLayout(container);
    containerLayout->setContentsMargins(12, 12, 12, 12);
    containerLayout->setSpacing(8);

    // Header & Search input
    auto headerLabel = new QLabel("⚡ Quick Node Search", container);
    headerLabel->setStyleSheet("color: #38bdf8; font-weight: bold; font-size: 13px;");
    containerLayout->addWidget(headerLabel);

    m_searchEdit = new QLineEdit(container);
    m_searchEdit->setPlaceholderText("Type node name (e.g. Inpaint, Gemini, Pose, 3D)...");
    m_searchEdit->setStyleSheet(
        "QLineEdit {"
        "  background: rgba(10, 15, 26, 0.75);"
        "  color: #f1f5f9;"
        "  border: 1px solid rgba(255, 255, 255, 0.16);"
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
    m_listWidget->setStyleSheet(
        "QListWidget {"
        "  background: transparent;"
        "  border: none;"
        "  color: #cbd5e1;"
        "  font-size: 12px;"
        "}"
        "QListWidget::item {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(255, 255, 255, 0.08), stop:1 rgba(255, 255, 255, 0.02));"
        "  border: 1px solid rgba(255, 255, 255, 0.10);"
        "  border-radius: 6px;"
        "  padding: 8px;"
        "  margin-bottom: 4px;"
        "}"
        "QListWidget::item:hover {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 rgba(255, 255, 255, 0.14), stop:1 rgba(255, 255, 255, 0.06));"
        "  border: 1px solid rgba(56, 189, 248, 0.6);"
        "  color: #ffffff;"
        "}"
        "QListWidget::item:selected {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #0284c7, stop:1 #0369a1);"
        "  border: 1px solid #38bdf8;"
        "  color: #ffffff;"
        "  font-weight: bold;"
        "}"
    );
    m_listWidget->setSpacing(3);
    containerLayout->addWidget(m_listWidget);

    auto tipLabel = new QLabel("Press ↑ / ↓ to navigate, Enter to spawn, Esc to cancel", container);
    tipLabel->setStyleSheet("color: #64748b; font-size: 10px; font-style: italic;");
    tipLabel->setAlignment(Qt::AlignCenter);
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
        { Canvas::NodeKind::ComfyWorkflow, "ComfyUI Workflow", "ComfyUI & Local", "Execute local ComfyUI workflow JSON with custom parameter bindings", "⚡" },
        { Canvas::NodeKind::DataReader, "JSON/CSV Dataset", "3D & Tools", "Dataset importer for automated batch workflows", "📁" },
        { Canvas::NodeKind::DataProtection, "Mini Games / Lounge", "Games (deferred)", "React DataProtection node is a mini-games wrapper; functionality not migrated", "🛡️" },
        { Canvas::NodeKind::ScriptGenerator, "Screenplay Writer", "AI & Chat", "Automated movie script and shot breakdown generator", "📜" },
        { Canvas::NodeKind::ScriptViewer, "Screenplay Reader", "AI & Chat", "Formatted script viewer with shot generator triggers", "📖" },
        { Canvas::NodeKind::Note, "Sticky Markdown Note", "3D & Tools", "Rich Markdown canvas documentation and annotations", "📝" },
        { Canvas::NodeKind::RerouteDot, "Reroute Junction", "3D & Tools", "Compact wire routing dot with direction flip", "🔘" }
    };

    renderFilteredList();
}

void QuickSearchOverlay::renderFilteredList() {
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
            item->setData(Qt::UserRole, static_cast<int>(entry.kind));
            m_listWidget->addItem(item);
        }
    }

    if (m_listWidget->count() > 0) {
        m_listWidget->setCurrentRow(0);
    }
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
    m_searchEdit->clear();
    renderFilteredList();

    // Adjust position to stay on screen
    QScreen* screen = QApplication::screenAt(screenPos);
    QRect screenGeom = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);

    int x = screenPos.x();
    int y = screenPos.y();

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

bool QuickSearchOverlay::eventFilter(QObject* watched, QEvent* event) {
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
