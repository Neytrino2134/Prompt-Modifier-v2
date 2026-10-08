#include "DialogChrome.h"
#include "WelcomeScreenDialog.h"
#include "Application.h"

namespace UI {

WelcomeScreenDialog::WelcomeScreenDialog(QWidget* parent)
    : QDialog(parent) {
    setWindowTitle("Welcome to PromptModifier2 v0.1.0 — Quick Start Templates");
    resize(820, 520);
    setStyleSheet(
        "QDialog { background-color: #0f172a; color: #e2e8f0; font-family: 'Manrope', sans-serif; }"
        "QPushButton { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: 8px; padding: 12px; text-align: left; }"
        "QPushButton:hover { background-color: rgba(2, 132, 199, 0.2); border-color: transparent; }"
        "QLabel { color: #94a3b8; }"
    );

    setupUi();
    installDialogChrome(this,static_cast<QVBoxLayout*>(layout()));
    Design::applyDialog(this);
}

void WelcomeScreenDialog::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(24, 24, 24, 24);
    mainLayout->setSpacing(16);

    auto* headerBox = new QWidget(this);
    auto* headerLayout = new QVBoxLayout(headerBox);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(4);

    auto* title = new QLabel(QString("<span style=\"font-family:'%1'; color:#ffffff; font-size:22px; font-weight:900;\">Prompt</span><span style=\"font-family:'%1'; color:#00d2ff; font-size:22px; font-weight:900;\">Modifier2</span> <span style=\"font-size:13px; color:#9ca3af;\">v0.1.0</span>").arg(App::Application::getTitleFontFamily()), headerBox);
    title->setFont(App::Application::getTitleFont(20.0f, QFont::Black));
    title->setTextFormat(Qt::RichText);
    headerLayout->addWidget(title);

    auto* subtitle = new QLabel("High-Performance GPU-Accelerated Node Workflow for Generative AI", headerBox);
    subtitle->setStyleSheet("color: #38bdf8; font-size: 13px; font-weight: 500;");
    headerLayout->addWidget(subtitle);

    mainLayout->addWidget(headerBox);

    auto* grid = new QGridLayout();
    grid->setSpacing(14);

    grid->addWidget(createTemplateCard("🌆", "Cyberpunk Scene", "Text Prompt -> Image Editor -> High-Res Image Output with Neon Lighting tags", QuickTemplate::CyberpunkScene), 0, 0);
    grid->addWidget(createTemplateCard("👤", "Character Sheet", "Character Card -> Character Analyzer -> Multi-Angle Character Generator", QuickTemplate::CharacterConceptSheet), 0, 1);
    grid->addWidget(createTemplateCard("🎨", "Image Inpainting Workflow", "Image Input -> Dual-Slot Inpaint & Mask Brush Node -> Image Output", QuickTemplate::ImageInpaintingWorkflow), 1, 0);
    grid->addWidget(createTemplateCard("🎬", "Video Storyboard Chaining", "Prompt Processor -> Image Sequence Generator -> Video Output Node", QuickTemplate::VideoStoryboardChaining), 1, 1);

    mainLayout->addLayout(grid, 1);

    auto* bottomRow = new QHBoxLayout();
    bottomRow->addStretch();

    auto* blankBtn = new QPushButton("Start with Blank Canvas", this);
    blankBtn->setStyleSheet("background-color: #334155; color: #cbd5e1; border-radius: 6px; padding: 8px 16px; font-weight: bold;");
    connect(blankBtn, &QPushButton::clicked, this, &QDialog::reject);
    bottomRow->addWidget(blankBtn);

    mainLayout->addLayout(bottomRow);
}

QWidget* WelcomeScreenDialog::createTemplateCard(const QString& icon, const QString& title, const QString& desc, QuickTemplate tmpl) {
    auto* btn = new QPushButton(this);
    btn->setCursor(Qt::PointingHandCursor);

    auto* layout = new QVBoxLayout(btn);
    layout->setContentsMargins(14, 14, 14, 14);
    layout->setSpacing(6);

    auto* topRow = new QHBoxLayout();
    auto* iconLbl = new QLabel(icon, btn);
    iconLbl->setStyleSheet("font-size: 22px;");
    topRow->addWidget(iconLbl);

    auto* titleLbl = new QLabel(QString("<b style='color:#ffffff; font-size:14px;'>%1</b>").arg(title), btn);
    titleLbl->setTextFormat(Qt::RichText);
    topRow->addWidget(titleLbl, 1);
    layout->addLayout(topRow);

    auto* descLbl = new QLabel(desc, btn);
    descLbl->setStyleSheet("color: #94a3b8; font-size: 11px;");
    descLbl->setWordWrap(true);
    layout->addWidget(descLbl);

    connect(btn, &QPushButton::clicked, this, [this, tmpl]() {
        onSelectTemplate(tmpl);
    });

    return btn;
}

void WelcomeScreenDialog::onSelectTemplate(QuickTemplate tmpl) {
    m_selectedTemplate = tmpl;
    m_templateSelected = true;
    emit templateChosen(tmpl);
    accept();
}

} // namespace UI
