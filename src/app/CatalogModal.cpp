#include "CatalogModal.h"
#include <QGroupBox>
#include <QScrollArea>
#include <QSplitter>

namespace UI {

CatalogModal::CatalogModal(QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("Catalog & Preset Library");
    setMinimumSize(850, 580);
    resize(920, 620);
    setModal(true);

    setupUi();
    populatePresets();
}

void CatalogModal::setupUi() {
    setStyleSheet(
        "QDialog {"
        "  background-color: #12151c;"
        "  color: #e2e8f0;"
        "}"
        "QLineEdit {"
        "  background-color: #1a1e28;"
        "  color: #f1f5f9;"
        "  border: 1px solid #334155;"
        "  border-radius: 6px;"
        "  padding: 8px 12px;"
        "  font-size: 13px;"
        "}"
        "QLineEdit:focus {"
        "  border: 1px solid #0284c7;"
        "}"
        "QTabWidget::pane {"
        "  border: 1px solid #283040;"
        "  background-color: #161a23;"
        "  border-radius: 6px;"
        "}"
        "QTabBar::tab {"
        "  background-color: #1a1f2b;"
        "  color: #94a3b8;"
        "  padding: 8px 16px;"
        "  margin-right: 4px;"
        "  border-top-left-radius: 6px;"
        "  border-top-right-radius: 6px;"
        "  font-weight: 600;"
        "  font-size: 12px;"
        "}"
        "QTabBar::tab:selected {"
        "  background-color: #0284c7;"
        "  color: #ffffff;"
        "}"
        "QListWidget {"
        "  background-color: transparent;"
        "  border: none;"
        "  outline: none;"
        "  font-size: 13px;"
        "}"
        "QListWidget::item {"
        "  padding: 10px 12px;"
        "  border-bottom: 1px solid #1e2430;"
        "  border-radius: 6px;"
        "  margin-bottom: 3px;"
        "  color: #cbd5e1;"
        "}"
        "QListWidget::item:hover {"
        "  background-color: #1e2536;"
        "  color: #ffffff;"
        "}"
        "QListWidget::item:selected {"
        "  background-color: #0369a1;"
        "  color: #ffffff;"
        "}"
        "QPushButton#addBtn {"
        "  background-color: #0284c7;"
        "  color: #ffffff;"
        "  font-weight: bold;"
        "  border: none;"
        "  border-radius: 6px;"
        "  padding: 8px 20px;"
        "  font-size: 13px;"
        "}"
        "QPushButton#addBtn:hover {"
        "  background-color: #0369a1;"
        "}"
        "QPushButton#closeBtn {"
        "  background-color: #334155;"
        "  color: #cbd5e1;"
        "  border: none;"
        "  border-radius: 6px;"
        "  padding: 8px 16px;"
        "  font-size: 13px;"
        "}"
        "QPushButton#closeBtn:hover {"
        "  background-color: #475569;"
        "}"
    );

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(18, 18, 18, 18);
    rootLayout->setSpacing(14);

    // Header Search Bar
    auto* topRow = new QHBoxLayout();
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText("🔍 Search presets, prompt modifiers, character cards, workflows...");
    connect(m_searchEdit, &QLineEdit::textChanged, this, &CatalogModal::onSearchTextChanged);
    topRow->addWidget(m_searchEdit);
    rootLayout->addLayout(topRow);

    // Splitter: Tabs on Left, Details on Right
    auto* splitter = new QSplitter(Qt::Horizontal, this);

    m_tabWidget = new QTabWidget(splitter);

    m_promptsList = new QListWidget(this);
    m_groupsList = new QListWidget(this);
    m_charactersList = new QListWidget(this);
    m_sequencesList = new QListWidget(this);

    m_tabWidget->addTab(m_promptsList, "💡 Prompt Library");
    m_tabWidget->addTab(m_groupsList, "📁 Workflow Groups");
    m_tabWidget->addTab(m_charactersList, "👤 Character Studio");
    m_tabWidget->addTab(m_sequencesList, "🎞️ Sequences & Anim");

    auto setupListConnect = [this](QListWidget* list) {
        connect(list, &QListWidget::itemDoubleClicked, this, &CatalogModal::onItemDoubleClicked);
        connect(list, &QListWidget::itemClicked, this, [this, list](QListWidgetItem* item) {
            QString id = item->data(Qt::UserRole).toString();
            for (const auto& entry : m_entries) {
                if (entry.id == id) {
                    m_selectedEntry = entry;
                    m_hasSelection = true;
                    m_previewTitle->setText(entry.icon + " " + entry.title);
                    m_previewDesc->setText(entry.description);
                    m_previewSnippet->setText(entry.promptSnippet.isEmpty() ? "No snippet preview." : entry.promptSnippet);
                    m_addBtn->setEnabled(true);
                    break;
                }
            }
        });
    };

    setupListConnect(m_promptsList);
    setupListConnect(m_groupsList);
    setupListConnect(m_charactersList);
    setupListConnect(m_sequencesList);

    splitter->addWidget(m_tabWidget);

    // Right Preview Panel
    auto* previewContainer = new QWidget(splitter);
    previewContainer->setStyleSheet("background-color: #161a23; border: 1px solid #283040; border-radius: 6px; padding: 12px;");
    auto* prevLayout = new QVBoxLayout(previewContainer);
    prevLayout->setSpacing(10);

    m_previewTitle = new QLabel("Select an Item", previewContainer);
    m_previewTitle->setStyleSheet("font-size: 16px; font-weight: bold; color: #38bdf8;");
    prevLayout->addWidget(m_previewTitle);

    m_previewDesc = new QLabel("Select any preset or workflow from the catalog to view details and add to canvas.", previewContainer);
    m_previewDesc->setStyleSheet("color: #94a3b8; font-size: 12px; line-height: 1.4;");
    m_previewDesc->setWordWrap(true);
    prevLayout->addWidget(m_previewDesc);

    auto* snipTitle = new QLabel("Prompt Snippet / Configuration:", previewContainer);
    snipTitle->setStyleSheet("font-size: 11px; font-weight: bold; color: #f59e0b; margin-top: 10px;");
    prevLayout->addWidget(snipTitle);

    m_previewSnippet = new QLabel("", previewContainer);
    m_previewSnippet->setStyleSheet("background-color: #0f1218; border: 1px solid #262e3d; border-radius: 5px; padding: 10px; color: #e2e8f0; font-family: monospace; font-size: 11px;");
    m_previewSnippet->setWordWrap(true);
    prevLayout->addWidget(m_previewSnippet, 1);

    splitter->addWidget(previewContainer);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);

    rootLayout->addWidget(splitter, 1);

    // Bottom Action Buttons
    auto* bottomRow = new QHBoxLayout();
    bottomRow->addStretch();

    m_closeBtn = new QPushButton("Close", this);
    m_closeBtn->setObjectName("closeBtn");
    connect(m_closeBtn, &QPushButton::clicked, this, &QDialog::reject);
    bottomRow->addWidget(m_closeBtn);

    m_addBtn = new QPushButton("➕ Add to Canvas", this);
    m_addBtn->setObjectName("addBtn");
    m_addBtn->setEnabled(false);
    connect(m_addBtn, &QPushButton::clicked, this, &CatalogModal::onAddClicked);
    bottomRow->addWidget(m_addBtn);

    rootLayout->addLayout(bottomRow);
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

    onSearchTextChanged("");
}

void CatalogModal::filterList(QListWidget* list, const QString& query, const QString& category) {
    list->clear();
    for (const auto& entry : m_entries) {
        if (entry.category != category) continue;
        if (!query.isEmpty()) {
            bool matches = entry.title.contains(query, Qt::CaseInsensitive) ||
                            entry.description.contains(query, Qt::CaseInsensitive) ||
                            entry.promptSnippet.contains(query, Qt::CaseInsensitive);
            if (!matches) continue;
        }

        auto* item = new QListWidgetItem(QString("%1  %2\n    %3").arg(entry.icon, entry.title, entry.description), list);
        item->setData(Qt::UserRole, entry.id);
        list->addItem(item);
    }
}

void CatalogModal::onSearchTextChanged(const QString& query) {
    filterList(m_promptsList, query, "prompts");
    filterList(m_groupsList, query, "groups");
    filterList(m_charactersList, query, "characters");
    filterList(m_sequencesList, query, "sequences");
}

void CatalogModal::onItemDoubleClicked(QListWidgetItem* item) {
    if (!item) return;
    QString id = item->data(Qt::UserRole).toString();
    for (const auto& entry : m_entries) {
        if (entry.id == id) {
            m_selectedEntry = entry;
            m_hasSelection = true;
            emit spawnPresetRequested(entry);
            accept();
            return;
        }
    }
}

void CatalogModal::onAddClicked() {
    if (m_hasSelection) {
        emit spawnPresetRequested(m_selectedEntry);
        accept();
    }
}

} // namespace UI
