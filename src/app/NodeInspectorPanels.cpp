#include "services/StoragePaths.h"
#include "NodeInspectorDialog.h"
#include "ApiKeyDialog.h"
#include "ImageEditorModal.h"
#include "../services/GeminiClient.h"
#include <QRandomGenerator>
#include <QMessageBox>
#include <QDir>
#include <QDateTime>
#include <QMimeData>
#include <QScrollArea>

namespace UI {

void NodeInspectorDialog::setupTextInputUi(QVBoxLayout *layout) {
    auto *textGroup = new QGroupBox("Text Prompt Content", this);
    auto *textLayout = new QVBoxLayout(textGroup);

    m_promptEdit = new QTextEdit(QString::fromStdString(m_node->getContentText()), this);
    m_promptEdit->setPlaceholderText("Type your prompt text here...");
    m_promptEdit->setMinimumHeight(140);
    textLayout->addWidget(m_promptEdit);

    // Quick Modifier Tag Chips
    auto *chipLabel = new QLabel("Quick Modifiers:", this);
    textLayout->addWidget(chipLabel);

    auto *chipLayout = new QHBoxLayout();
    QStringList tags = {"masterpiece",    "highly detailed",    "8k resolution",
                        "photorealistic", "cinematic lighting", "unreal engine 5"};
    for (const auto &tag : tags) {
        auto *btn = new QPushButton("+" + tag, this);
        btn->setObjectName("tagBtn");
        connect(btn, &QPushButton::clicked, [this, tag]() { onInsertTag(tag); });
        chipLayout->addWidget(btn);
    }
    chipLayout->addStretch();
    textLayout->addLayout(chipLayout);

    layout->addWidget(textGroup);
}

void NodeInspectorDialog::setupImageInputUi(QVBoxLayout *layout) {
    auto *imgGroup = new QGroupBox("Image Source", this);
    auto *imgLayout = new QVBoxLayout(imgGroup);

    auto *pathLayout = new QHBoxLayout();
    m_pathAEdit = new QLineEdit(
        QString::fromStdString(m_node->getProperty("image_path", m_node->getImagePathA())), this);
    m_pathAEdit->setPlaceholderText("Select image path...");
    pathLayout->addWidget(m_pathAEdit);

    auto *browseBtn = new QPushButton("Browse...", this);
    browseBtn->setObjectName("secondaryBtn");
    connect(browseBtn, &QPushButton::clicked, this, &NodeInspectorDialog::onBrowseSlotA);
    pathLayout->addWidget(browseBtn);

    auto *pasteBtn = new QPushButton("Paste", this);
    pasteBtn->setObjectName("secondaryBtn");
    connect(pasteBtn, &QPushButton::clicked, this, &NodeInspectorDialog::onPasteSlotA);
    pathLayout->addWidget(pasteBtn);

    auto *clearBtn = new QPushButton("Clear", this);
    clearBtn->setObjectName("secondaryBtn");
    connect(clearBtn, &QPushButton::clicked, this, &NodeInspectorDialog::onClearSlotA);
    pathLayout->addWidget(clearBtn);

    imgLayout->addLayout(pathLayout);

    // Thumbnail Preview Box
    m_previewALabel = new QLabel("No image loaded", this);
    m_previewALabel->setAlignment(Qt::AlignCenter);
    m_previewALabel->setStyleSheet(
        "background-color: #0f1218; border: 1px dashed #334155; border-radius: 4px; min-height: 120px;");
    imgLayout->addWidget(m_previewALabel);

    if (!m_pathAEdit->text().isEmpty()) {
        updatePreviewA(m_pathAEdit->text());
    }

    layout->addWidget(imgGroup);
}

void NodeInspectorDialog::setupPromptProcessorUi(QVBoxLayout *layout) {
    auto *procGroup = new QGroupBox("Prompt Combination & Style Modifiers", this);
    auto *procLayout = new QVBoxLayout(procGroup);

    procLayout->addWidget(new QLabel("Prefix (Prepended to base prompt):"));
    m_prefixEdit = new QTextEdit(QString::fromStdString(m_node->getProperty("prefix", "")), this);
    m_prefixEdit->setMaximumHeight(50);
    procLayout->addWidget(m_prefixEdit);

    procLayout->addWidget(new QLabel("Style Preset:"));
    m_styleCombo = new QComboBox(this);
    m_styleCombo->addItems({"None / Custom", "Cinematic Film (35mm)", "Photorealistic 8K", "Anime Cyberpunk",
                            "Digital Fantasy Art", "Watercolor Illustration", "3D Octane Render",
                            "Vaporwave Neon"});
    procLayout->addWidget(m_styleCombo);

    procLayout->addWidget(new QLabel("Modifiers (Appended to base prompt):"));
    m_modifiersEdit = new QTextEdit(QString::fromStdString(m_node->getProperty("modifiers", "")), this);
    m_modifiersEdit->setMaximumHeight(50);
    procLayout->addWidget(m_modifiersEdit);

    procLayout->addWidget(new QLabel("Negative Prompt:"));
    m_negativePromptEdit =
        new QTextEdit(QString::fromStdString(m_node->getProperty(
                          "negative_prompt", "blurry, low quality, distorted, extra limbs")),
                      this);
    m_negativePromptEdit->setMaximumHeight(50);
    procLayout->addWidget(m_negativePromptEdit);

    auto *enhBtn = new QPushButton("⚡ Enhance Prompt with Gemini AI", this);
    enhBtn->setStyleSheet(
        "background-color: #d97706; color: white; font-weight: bold; padding: 8px; border-radius: 4px;");
    connect(enhBtn, &QPushButton::clicked, this, &NodeInspectorDialog::onTriggerEnhancePrompt);
    procLayout->addWidget(enhBtn);

    layout->addWidget(procGroup);
}

void NodeInspectorDialog::setupImageOutputUi(QVBoxLayout *layout) {
    auto *outGroup = new QGroupBox("Generation Parameters", this);
    auto *outLayout = new QGridLayout(outGroup);
    outLayout->setSpacing(10);

    outLayout->addWidget(new QLabel("Target AI Model:"), 0, 0);
    m_modelCombo = new QComboBox(this);
    m_modelCombo->addItems(
        {"Imagen 3 (Google)", "Imagen 3 Fast", "Gemini 2.0 Flash", "Gemini 1.5 Pro", "DALL-E 3 (OpenAI)"});
    m_modelCombo->setCurrentText(QString::fromStdString(m_node->getModel()));
    outLayout->addWidget(m_modelCombo, 0, 1);

    outLayout->addWidget(new QLabel("Aspect Ratio:"), 1, 0);
    m_aspectCombo = new QComboBox(this);
    m_aspectCombo->addItems({"1:1 (Square)", "16:9 (Landscape)", "9:16 (Portrait / Story)", "4:3 (Standard)",
                             "3:4 (Tall)", "21:9 (Ultrawide Cinema)"});
    outLayout->addWidget(m_aspectCombo, 1, 1);

    outLayout->addWidget(new QLabel("Output Resolution:"), 2, 0);
    m_resolutionCombo = new QComboBox(this);
    m_resolutionCombo->addItems({"1024x1024 (1K)", "1280x720 (720p)", "1920x1080 (1080p FHD)",
                                 "2048x2048 (2K)", "3840x2160 (4K UHD)"});
    outLayout->addWidget(m_resolutionCombo, 2, 1);

    outLayout->addWidget(new QLabel("Seed:"), 3, 0);
    auto *seedLayout = new QHBoxLayout();
    m_seedEdit = new QLineEdit(QString::fromStdString(m_node->getProperty("seed", "-1")), this);
    seedLayout->addWidget(m_seedEdit);
    auto *randSeedBtn = new QPushButton("🎲 Randomize", this);
    randSeedBtn->setObjectName("secondaryBtn");
    connect(randSeedBtn, &QPushButton::clicked, this, &NodeInspectorDialog::onRandomizeSeed);
    seedLayout->addWidget(randSeedBtn);
    outLayout->addLayout(seedLayout, 3, 1);

    auto *genBtn = new QPushButton("✨ RUN AI IMAGE GENERATION (Imagen 3)", this);
    genBtn->setStyleSheet("background-color: #16a34a; color: white; font-weight: bold; padding: 10px; "
                          "font-size: 13px; border-radius: 6px;");
    connect(genBtn, &QPushButton::clicked, this, &NodeInspectorDialog::onTriggerGenerateImage);
    outLayout->addWidget(genBtn, 4, 0, 1, 2);

    layout->addWidget(outGroup);
}

void NodeInspectorDialog::setupImageEditorUi(QVBoxLayout *layout) {
    auto *editorGroup = new QGroupBox("⚡ AI Image Editor & Inpainting Pipeline", this);
    auto *editorLayout = new QVBoxLayout(editorGroup);

    // Dual Slot Grid (Slot A & Slot B)
    auto *slotsGrid = new QGridLayout();

    // Slot A: Source Image
    auto *slotABox = new QGroupBox("Slot A: Source Image", this);
    auto *slotALayout = new QVBoxLayout(slotABox);

    auto *rowA = new QHBoxLayout();
    m_pathAEdit = new QLineEdit(QString::fromStdString(m_node->getImagePathA()), this);
    m_pathAEdit->setPlaceholderText("Source image path...");
    rowA->addWidget(m_pathAEdit);
    auto *browseA = new QPushButton("Browse...", this);
    browseA->setObjectName("secondaryBtn");
    connect(browseA, &QPushButton::clicked, this, &NodeInspectorDialog::onBrowseSlotA);
    rowA->addWidget(browseA);
    auto *pasteA = new QPushButton("Paste", this);
    pasteA->setObjectName("secondaryBtn");
    connect(pasteA, &QPushButton::clicked, this, &NodeInspectorDialog::onPasteSlotA);
    rowA->addWidget(pasteA);
    slotALayout->addLayout(rowA);

    m_previewALabel = new QLabel("Slot A Empty", this);
    m_previewALabel->setAlignment(Qt::AlignCenter);
    m_previewALabel->setStyleSheet(
        "background-color: #0f1218; border: 1px dashed #38bdf8; border-radius: 4px; min-height: 80px;");
    slotALayout->addWidget(m_previewALabel);
    if (!m_pathAEdit->text().isEmpty())
        updatePreviewA(m_pathAEdit->text());

    slotsGrid->addWidget(slotABox, 0, 0);

    // Slot B: Blend / Style Image
    auto *slotBBox = new QGroupBox("Slot B: Blend / Style Reference", this);
    auto *slotBLayout = new QVBoxLayout(slotBBox);

    auto *rowB = new QHBoxLayout();
    m_pathBEdit = new QLineEdit(QString::fromStdString(m_node->getImagePathB()), this);
    m_pathBEdit->setPlaceholderText("Style or mask path...");
    rowB->addWidget(m_pathBEdit);
    auto *browseB = new QPushButton("Browse...", this);
    browseB->setObjectName("secondaryBtn");
    connect(browseB, &QPushButton::clicked, this, &NodeInspectorDialog::onBrowseSlotB);
    rowB->addWidget(browseB);
    auto *pasteB = new QPushButton("Paste", this);
    pasteB->setObjectName("secondaryBtn");
    connect(pasteB, &QPushButton::clicked, this, &NodeInspectorDialog::onPasteSlotB);
    rowB->addWidget(pasteB);
    slotBLayout->addLayout(rowB);

    m_previewBLabel = new QLabel("Slot B Empty", this);
    m_previewBLabel->setAlignment(Qt::AlignCenter);
    m_previewBLabel->setStyleSheet(
        "background-color: #0f1218; border: 1px dashed #c084fc; border-radius: 4px; min-height: 80px;");
    slotBLayout->addWidget(m_previewBLabel);
    if (!m_pathBEdit->text().isEmpty())
        updatePreviewB(m_pathBEdit->text());

    slotsGrid->addWidget(slotBBox, 0, 1);

    editorLayout->addLayout(slotsGrid);

    // Inpainting / Edit Prompt Box
    editorLayout->addWidget(new QLabel("AI Edit & Inpainting Instructions:"));
    m_promptEdit = new QTextEdit(QString::fromStdString(m_node->getContentText()), this);
    m_promptEdit->setPlaceholderText("Describe the modifications (e.g. 'Replace background with cyberpunk "
                                     "neon city', 'Add golden crown', 'Change lighting to sunset')...");
    m_promptEdit->setMaximumHeight(70);
    editorLayout->addWidget(m_promptEdit);

    // Quick Inpainting Tag Chips
    auto *chipLayout = new QHBoxLayout();
    QStringList editChips = {"+ remove background", "+ replace clothes", "+ cinematic neon lights",
                             "+ anime art style", "+ expand edges"};
    for (const auto &chip : editChips) {
        auto *btn = new QPushButton(chip, this);
        btn->setObjectName("tagBtn");
        connect(btn, &QPushButton::clicked, [this, chip]() { onInsertTag(chip); });
        chipLayout->addWidget(btn);
    }
    chipLayout->addStretch();
    editorLayout->addLayout(chipLayout);

    // Editing Controls Bar (Aspect, Resolution, Outpainting, Strength)
    auto *controlsGrid = new QGridLayout();
    controlsGrid->setSpacing(8);

    controlsGrid->addWidget(new QLabel("Aspect Ratio:"), 0, 0);
    m_aspectCombo = new QComboBox(this);
    m_aspectCombo->addItems(
        {"1:1 (Square)", "16:9 (Landscape)", "9:16 (Portrait)", "4:3 (Standard)", "21:9 (Ultrawide)"});
    m_aspectCombo->setCurrentText(QString::fromStdString(m_node->getAspectRatio()));
    controlsGrid->addWidget(m_aspectCombo, 0, 1);

    controlsGrid->addWidget(new QLabel("Resolution:"), 0, 2);
    m_resolutionCombo = new QComboBox(this);
    m_resolutionCombo->addItems({"1024x1024", "1280x720 (720p)", "1920x1080 (1080p)", "2048x2048 (2K)"});
    m_resolutionCombo->setCurrentText(QString::fromStdString(m_node->getResolution()));
    controlsGrid->addWidget(m_resolutionCombo, 0, 3);

    m_outpaintCheck = new QCheckBox("📐 Enable Infinite Outpainting / Canvas Expansion", this);
    m_outpaintCheck->setChecked(m_node->getProperty("outpaint", "false") == "true");
    controlsGrid->addWidget(m_outpaintCheck, 1, 0, 1, 4);

    editorLayout->addLayout(controlsGrid);

    // Flagship AI Action Buttons Row
    auto *btnRow = new QHBoxLayout();
    auto *maskModalBtn = new QPushButton("🎨 Open Mask Brush & Inpaint Modal...", this);
    maskModalBtn->setStyleSheet("background-color: #0284c7; color: white; font-weight: bold; padding: 10px; "
                                "font-size: 13px; border-radius: 6px;");
    connect(maskModalBtn, &QPushButton::clicked, this, [this]() {
        QString imgPath = m_pathAEdit ? m_pathAEdit->text() : "";
        if (imgPath.isEmpty()) {
            QMessageBox::warning(this, "Image Required", "Please select or paste an image in Slot A first.");
            return;
        }
        auto *modal = new ImageEditorModal(imgPath, this);
        modal->setAttribute(Qt::WA_DeleteOnClose);
        modal->setModal(false);
        connect(modal, &QDialog::accepted, this, [this, modal]() {
            if (!modal->getPrompt().isEmpty() && m_promptEdit) {
                m_promptEdit->setText(modal->getPrompt());
            }
        });
        modal->show();
        modal->raise();
        modal->activateWindow();
    });
    btnRow->addWidget(maskModalBtn);

    auto *editBtn = new QPushButton("⚡ RUN AI EDIT / INPAINT IMAGE", this);
    editBtn->setStyleSheet("background-color: #ea580c; color: white; font-weight: bold; padding: 10px; "
                           "font-size: 13px; border-radius: 6px;");
    connect(editBtn, &QPushButton::clicked, this, &NodeInspectorDialog::onTriggerAiEdit);
    btnRow->addWidget(editBtn);

    editorLayout->addLayout(btnRow);

    layout->addWidget(editorGroup);
}

void NodeInspectorDialog::setupNoteUi(QVBoxLayout *layout) {
    auto *noteGroup = new QGroupBox("Sticky Note Content", this);
    auto *noteLayout = new QVBoxLayout(noteGroup);

    m_promptEdit = new QTextEdit(QString::fromStdString(m_node->getContentText()), this);
    m_promptEdit->setPlaceholderText("Write your notes, ideas, or workflow reminders here...");
    m_promptEdit->setMinimumHeight(160);
    noteLayout->addWidget(m_promptEdit);

    layout->addWidget(noteGroup);
}

void NodeInspectorDialog::setupGenericUi(QVBoxLayout *layout) {
    auto *genGroup = new QGroupBox("Node Content", this);
    auto *genLayout = new QVBoxLayout(genGroup);

    m_promptEdit = new QTextEdit(QString::fromStdString(m_node->getContentText()), this);
    m_promptEdit->setPlaceholderText("Node parameters or prompt data...");
    m_promptEdit->setMinimumHeight(120);
    genLayout->addWidget(m_promptEdit);

    if (m_node->getKind() == Canvas::NodeKind::Translator) {
        auto *transBtn = new QPushButton("🌐 Translate Prompt to English Keywords", this);
        transBtn->setStyleSheet(
            "background-color: #0d9488; color: white; font-weight: bold; padding: 8px; border-radius: 4px;");
        connect(transBtn, &QPushButton::clicked, this, &NodeInspectorDialog::onTriggerTranslate);
        genLayout->addWidget(transBtn);
    } else if (m_node->getKind() == Canvas::NodeKind::ImageAnalyzer) {
        auto *aBtn = new QPushButton("🔍 Run Multimodal Vision Analysis", this);
        aBtn->setStyleSheet(
            "background-color: #7c3aed; color: white; font-weight: bold; padding: 8px; border-radius: 4px;");
        connect(aBtn, &QPushButton::clicked, this, &NodeInspectorDialog::onTriggerAnalyze);
        genLayout->addWidget(aBtn);
    }

    if (m_node->getKind() == Canvas::NodeKind::ThreeDGenerator ||
        m_node->getKind() == Canvas::NodeKind::DataReader ||
        m_node->getKind() == Canvas::NodeKind::Translator) {
        auto *properties = new QGroupBox("Execution settings", this);
        auto *grid = new QGridLayout(properties);
        int row = 0;
        auto textProperty = [&](const char *label, const char *key, const char *fallback, bool browse) {
            auto *edit =
                new QLineEdit(QString::fromStdString(m_node->getProperty(key, fallback)), properties);
            edit->setProperty("nodePropertyKey", key);
            grid->addWidget(new QLabel(label, properties), row, 0);
            grid->addWidget(edit, row, 1);
            if (browse) {
                auto *button = new QPushButton("Browse", properties);
                grid->addWidget(button, row, 2);
                connect(button, &QPushButton::clicked, this, [this, edit] {
                    auto path =
                        QFileDialog::getOpenFileName(this, "Select input file", Services::StoragePaths::root(), "All files (*.*)");
                    if (!path.isEmpty())
                        edit->setText(path);
                });
            }
            ++row;
        };
        auto choiceProperty = [&](const char *label, const char *key, const QStringList &options,
                                  const char *fallback) {
            auto *combo = new QComboBox(properties);
            combo->addItems(options);
            combo->setCurrentText(QString::fromStdString(m_node->getProperty(key, fallback)));
            combo->setProperty("nodePropertyKey", key);
            grid->addWidget(new QLabel(label, properties), row, 0);
            grid->addWidget(combo, row++, 1);
        };
        auto boolProperty = [&](const char *label, const char *key, bool fallback) {
            auto *check = new QCheckBox(label, properties);
            check->setChecked(m_node->getProperty(key, fallback ? "true" : "false") == "true");
            check->setProperty("nodePropertyKey", key);
            grid->addWidget(check, row++, 0, 1, 2);
        };
        if (m_node->getKind() == Canvas::NodeKind::ThreeDGenerator) {
            choiceProperty("Mode", "threed_mode", {"image_to_3d", "multiview_to_3d"}, "multiview_to_3d");
            textProperty("Front (required)", "threed_front_path", "", true);
            textProperty("Left", "threed_left_path", "", true);
            textProperty("Back", "threed_back_path", "", true);
            textProperty("Right", "threed_right_path", "", true);
            textProperty("Model version", "threed_model_version", "v2.5-20250123", false);
            choiceProperty("Texture quality", "threed_texture_quality", {"standard", "detailed", "extreme"},
                           "standard");
            choiceProperty("Texture alignment", "threed_texture_alignment", {"original_image", "geometry"},
                           "original_image");
            boolProperty("Generate texture", "threed_texture", true);
            boolProperty("PBR", "threed_pbr", true);
            boolProperty("Quad mesh", "threed_quad_mesh", false);
            textProperty("Face limit (0 = automatic)", "threed_face_limit", "0", false);
            textProperty("Geometry seed (-1 = automatic)", "threed_model_seed", "-1", false);
            textProperty("Texture seed (-1 = automatic)", "threed_texture_seed", "-1", false);
            auto *hint = new QLabel(
                "Apply settings, then run the canvas graph. Connected view ports override file inputs.",
                properties);
            hint->setWordWrap(true);
            grid->addWidget(hint, row++, 0, 1, 3);
        } else if (m_node->getKind() == Canvas::NodeKind::DataReader)
            textProperty("TXT / JSON / CSV file", "file_path", "", true);
        else
            choiceProperty(
                "Target language", "target_language",
                {"English", "Russian", "Japanese", "German", "French", "Spanish", "Chinese", "Korean"},
                "English");
        layout->addWidget(properties);
    }

    layout->addWidget(genGroup);
}

} // namespace UI
