#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QDialog>
#include <QLineEdit>
#include <QTextEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QSlider>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QFileDialog>
#include <QClipboard>
#include <QGuiApplication>
#include <QPixmap>
#include <QFileInfo>
#include <memory>

#include "../canvas/NodeEntity.h"

namespace UI {

class NodeInspectorDialog : public QDialog {
    Q_OBJECT

public:
    explicit NodeInspectorDialog(std::shared_ptr<Canvas::NodeEntity> node, QWidget* parent = nullptr);
    ~NodeInspectorDialog() override = default;

    bool isApplied() const { return m_applied; }

private slots:
    void onApplyAndClose();
    void onBrowseSlotA();
    void onPasteSlotA();
    void onClearSlotA();
    void onBrowseSlotB();
    void onPasteSlotB();
    void onClearSlotB();
    void onRandomizeSeed();
    void onInsertTag(const QString& tag);
    void onTriggerAiEdit();
    void onTriggerGenerateImage();
    void onTriggerEnhancePrompt();
    void onTriggerTranslate();
    void onTriggerAnalyze();

private:
    void setupUi();
    void setupTextInputUi(QVBoxLayout* layout);
    void setupImageInputUi(QVBoxLayout* layout);
    void setupPromptProcessorUi(QVBoxLayout* layout);
    void setupImageOutputUi(QVBoxLayout* layout);
    void setupImageEditorUi(QVBoxLayout* layout);
    void setupNoteUi(QVBoxLayout* layout);
    void setupGenericUi(QVBoxLayout* layout);

    void updatePreviewA(const QString& path);
    void updatePreviewB(const QString& path);

    std::shared_ptr<Canvas::NodeEntity> m_node;
    bool m_applied{false};

    // Common UI elements
    QLineEdit* m_titleEdit{nullptr};
    QLineEdit* m_subtitleEdit{nullptr};

    // Node-specific widgets
    QTextEdit* m_promptEdit{nullptr};
    QLineEdit* m_pathAEdit{nullptr};
    QLineEdit* m_pathBEdit{nullptr};
    QLabel* m_previewALabel{nullptr};
    QLabel* m_previewBLabel{nullptr};
    QComboBox* m_aspectCombo{nullptr};
    QComboBox* m_resolutionCombo{nullptr};
    QComboBox* m_modelCombo{nullptr};
    QComboBox* m_styleCombo{nullptr};
    QCheckBox* m_outpaintCheck{nullptr};
    QLineEdit* m_seedEdit{nullptr};
    QSlider* m_guidanceSlider{nullptr};
    QLabel* m_guidanceValLabel{nullptr};
    QSlider* m_strengthSlider{nullptr};
    QLabel* m_strengthValLabel{nullptr};

    // Prompt processor specific
    QTextEdit* m_prefixEdit{nullptr};
    QTextEdit* m_modifiersEdit{nullptr};
    QTextEdit* m_negativePromptEdit{nullptr};
};

} // namespace UI
