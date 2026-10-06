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

void NodeInspectorDialog::onRandomizeSeed() {
    quint32 seed = QRandomGenerator::global()->generate();
    if (m_seedEdit)
        m_seedEdit->setText(QString::number(seed));
}

void NodeInspectorDialog::onInsertTag(const QString &tag) {
    if (m_promptEdit) {
        QString cur = m_promptEdit->toPlainText();
        if (!cur.isEmpty() && !cur.endsWith(", ") && !cur.endsWith(",")) {
            cur += ", ";
        }
        cur += tag;
        m_promptEdit->setPlainText(cur);
    }
}

void NodeInspectorDialog::onApplyAndClose() {
    if (!m_node) {
        reject();
        return;
    }

    if (m_titleEdit) {
        m_node->setTitle(m_titleEdit->text().toStdString());
    }
    if (m_subtitleEdit) {
        m_node->setSubtitle(m_subtitleEdit->text().toStdString());
    }
    if (m_promptEdit) {
        m_node->setContentText(m_promptEdit->toPlainText().toStdString());
    }
    if (m_pathAEdit) {
        m_node->setImagePathA(m_pathAEdit->text().toStdString());
        if (m_node->getKind() == Canvas::NodeKind::ImageInput) {
            m_node->setProperty("image_path", m_pathAEdit->text().toStdString());
        }
    }
    if (m_pathBEdit) {
        m_node->setImagePathB(m_pathBEdit->text().toStdString());
    }
    if (m_aspectCombo) {
        m_node->setAspectRatio(m_aspectCombo->currentText().toStdString());
    }
    if (m_resolutionCombo) {
        m_node->setResolution(m_resolutionCombo->currentText().toStdString());
    }
    if (m_modelCombo) {
        m_node->setModel(m_modelCombo->currentText().toStdString());
    }
    if (m_outpaintCheck) {
        m_node->setProperty("outpaint", m_outpaintCheck->isChecked() ? "true" : "false");
    }
    if (m_prefixEdit) {
        m_node->setProperty("prefix", m_prefixEdit->toPlainText().toStdString());
    }
    if (m_modifiersEdit) {
        m_node->setProperty("modifiers", m_modifiersEdit->toPlainText().toStdString());
    }
    if (m_negativePromptEdit) {
        m_node->setProperty("negative_prompt", m_negativePromptEdit->toPlainText().toStdString());
    }
    if (m_styleCombo) {
        m_node->setProperty("style_preset", m_styleCombo->currentText().toStdString());
    }
    if (m_seedEdit) {
        m_node->setProperty("seed", m_seedEdit->text().toStdString());
    }

    for (auto *widget : findChildren<QWidget *>()) {
        const auto key = widget->property("nodePropertyKey").toString();
        if (key.isEmpty())
            continue;
        QString value;
        if (auto *edit = qobject_cast<QLineEdit *>(widget))
            value = edit->text().trimmed();
        else if (auto *combo = qobject_cast<QComboBox *>(widget))
            value = combo->currentText();
        else if (auto *check = qobject_cast<QCheckBox *>(widget))
            value = check->isChecked() ? "true" : "false";
        m_node->setProperty(key.toStdString(), value.toStdString());
    }

    // Force node texture cache invalidation so updated content is immediately re-rendered on GPU
    m_node->markDirty();

    m_applied = true;
    accept();
}

void NodeInspectorDialog::onTriggerAiEdit() {
    if (!Services::GeminiClient::instance().hasApiKey()) {
        ApiKeyDialog dlg(this);
        if (dlg.exec() != QDialog::Accepted || !Services::GeminiClient::instance().hasApiKey()) {
            return;
        }
    }

    QString pathA = m_pathAEdit ? m_pathAEdit->text().trimmed() : "";
    if (pathA.isEmpty() || !QFile::exists(pathA)) {
        QMessageBox::warning(
            this, "Slot A Required",
            "Please select or paste an image into Slot A (Source Image) before running AI Edit.");
        return;
    }

    QString pathB = m_pathBEdit ? m_pathBEdit->text().trimmed() : "";
    QString prompt = m_promptEdit ? m_promptEdit->toPlainText().trimmed() : "";
    QString ar = m_aspectCombo ? m_aspectCombo->currentText() : "1:1";
    QString res = m_resolutionCombo ? m_resolutionCombo->currentText() : "1024x1024";
    bool outpaint = m_outpaintCheck ? m_outpaintCheck->isChecked() : false;

    setEnabled(false);
    setWindowTitle("AI Image Editor — Editing / Inpainting...");

    Services::GeminiClient::instance().editImage(
        pathA, pathB, prompt, ar, res, outpaint,
        [this](bool success, const QString &savedPath, const QString &errorMsg) {
            setEnabled(true);
            setWindowTitle(QString("Node Inspector — %1").arg(QString::fromStdString(m_node->getTitle())));

            if (success && !savedPath.isEmpty()) {
                m_node->setOutputImagePath(savedPath.toStdString());
                m_node->setImagePathA(savedPath.toStdString());
                if (m_pathAEdit)
                    m_pathAEdit->setText(savedPath);
                updatePreviewA(savedPath);
                m_node->markDirty();
                QMessageBox::information(this, "AI Edit Complete",
                                         QString("Edited image created successfully:\n%1").arg(savedPath));
            } else {
                QMessageBox::warning(this, "AI Edit Failed",
                                     errorMsg.isEmpty() ? "Generation failed" : errorMsg);
            }
        });
}

void NodeInspectorDialog::onTriggerGenerateImage() {
    if (!Services::GeminiClient::instance().hasApiKey()) {
        ApiKeyDialog dlg(this);
        if (dlg.exec() != QDialog::Accepted || !Services::GeminiClient::instance().hasApiKey()) {
            return;
        }
    }

    QString prompt = m_promptEdit ? m_promptEdit->toPlainText().trimmed() : "";
    if (prompt.isEmpty()) {
        QMessageBox::warning(this, "Prompt Required", "Please enter a prompt before generating an image.");
        return;
    }

    QString model = m_modelCombo ? m_modelCombo->currentText() : "Imagen 3";
    QString ar = m_aspectCombo ? m_aspectCombo->currentText() : "1:1";
    QString res = m_resolutionCombo ? m_resolutionCombo->currentText() : "1024x1024";

    setEnabled(false);
    setWindowTitle("Generating Image via Imagen 3...");

    Services::GeminiClient::instance().generateImage(
        prompt, model, ar, res, [this](bool success, const QString &savedPath, const QString &errorMsg) {
            setEnabled(true);
            setWindowTitle(QString("Node Inspector — %1").arg(QString::fromStdString(m_node->getTitle())));

            if (success && !savedPath.isEmpty()) {
                m_node->setOutputImagePath(savedPath.toStdString());
                m_node->markDirty();
                QMessageBox::information(this, "Image Generated",
                                         QString("Image generated successfully:\n%1").arg(savedPath));
            } else {
                QMessageBox::warning(this, "Generation Failed",
                                     errorMsg.isEmpty() ? "Generation failed" : errorMsg);
            }
        });
}

void NodeInspectorDialog::onTriggerEnhancePrompt() {
    if (!Services::GeminiClient::instance().hasApiKey()) {
        ApiKeyDialog dlg(this);
        if (dlg.exec() != QDialog::Accepted || !Services::GeminiClient::instance().hasApiKey()) {
            return;
        }
    }

    QString text = m_promptEdit ? m_promptEdit->toPlainText().trimmed() : "";
    if (text.isEmpty() && m_prefixEdit)
        text = m_prefixEdit->toPlainText().trimmed();
    if (text.isEmpty())
        text = "a futuristic cyberpunk cityscape";

    setEnabled(false);
    Services::GeminiClient::instance().enhancePrompt(
        text, false, [this](bool success, const QString &result) {
            setEnabled(true);
            if (success && !result.isEmpty()) {
                if (m_modifiersEdit) {
                    m_modifiersEdit->setPlainText(result);
                } else if (m_promptEdit) {
                    m_promptEdit->setPlainText(result);
                }
            } else {
                QMessageBox::warning(this, "Enhancement Failed", "Failed to enhance prompt with Gemini AI.");
            }
        });
}

void NodeInspectorDialog::onTriggerTranslate() {
    if (!Services::GeminiClient::instance().hasApiKey()) {
        ApiKeyDialog dlg(this);
        if (dlg.exec() != QDialog::Accepted || !Services::GeminiClient::instance().hasApiKey()) {
            return;
        }
    }

    QString text = m_promptEdit ? m_promptEdit->toPlainText().trimmed() : "";
    if (text.isEmpty())
        return;

    setEnabled(false);
    Services::GeminiClient::instance().translateToPrompt(
        text, "English", [this](bool success, const QString &result) {
            setEnabled(true);
            if (success && !result.isEmpty() && m_promptEdit) {
                m_promptEdit->setPlainText(result);
            }
        });
}

void NodeInspectorDialog::onTriggerAnalyze() {
    if (!Services::GeminiClient::instance().hasApiKey()) {
        ApiKeyDialog dlg(this);
        if (dlg.exec() != QDialog::Accepted || !Services::GeminiClient::instance().hasApiKey()) {
            return;
        }
    }

    QString pathA = m_pathAEdit ? m_pathAEdit->text().trimmed() : "";
    if (pathA.isEmpty() || !QFile::exists(pathA)) {
        QMessageBox::warning(this, "Image Required", "Please select an image file to analyze.");
        return;
    }

    setEnabled(false);
    Services::GeminiClient::instance().analyzeImage(pathA, "", [this](bool success, const QString &result) {
        setEnabled(true);
        if (success && !result.isEmpty() && m_promptEdit) {
            m_promptEdit->setPlainText(result);
        }
    });
}

} // namespace UI
