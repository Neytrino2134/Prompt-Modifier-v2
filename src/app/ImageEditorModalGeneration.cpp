#include "ImageEditorModal.h"
#include "../services/GeminiClient.h"
#include <QPainterPath>
#include <QColor>
#include <QMessageBox>
#include <QBuffer>
#include <QDir>
#include <QPointer>
#include <QUuid>
#include <QStandardPaths>
#include <QTimer>
#include <QGroupBox>
#include <QScrollArea>
#include <cmath>

namespace UI {

void ImageEditorModal::onRemoveObject() {
    if (!m_paintCanvas || m_isProcessing)
        return;
    m_isProcessing = true;
    m_statusLabel->setStyleSheet("color: #38bdf8;");
    m_statusLabel->setText("⚡ Sending image + markings to REMOVE RED objects and KEEP GREEN objects...");

    m_paintCanvas->commitStroke();

    // Composite base image + raster colored markings
    QImage composite = m_paintCanvas->sourceImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
        QPainter p(&composite);
        if (!m_paintCanvas->getRasterEdits().isNull()) {
            p.drawImage(0, 0, m_paintCanvas->getRasterEdits());
        }
    }

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/masks";
    QDir().mkpath(dir);
    const QString tempMarked =
        dir + "/obj_remove_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
    composite.save(tempMarked, "PNG");

    const QString prompt = "Modify the image based on the colored markings: 1. REMOVE objects covered in "
                           "RED. 2. STRICTLY PRESERVE and do NOT change objects covered in GREEN. Fill the "
                           "removed red areas naturally to match the surroundings.";

    Services::ImageRequest request;
    request.images << tempMarked;
    request.prompt = prompt;
    request.model = m_model.isEmpty() ? "gemini-2.5-flash-image" : m_model;
    request.aspectRatio = m_ratio;
    request.resolution = m_resolution;
    request.nodeTitle = "Image Editor: Remove Object";

    QPointer<ImageEditorModal> guard(this);
    m_taskId = Services::GeminiClient::instance().submitImage(
        request, [guard, tempMarked](bool success, const QString &path, const QString &error) {
            QFile::remove(tempMarked);
            if (!guard)
                return;
            guard->m_taskId.clear();
            guard->m_isProcessing = false;
            guard->m_statusLabel->setText(success ? "Object removal complete: " + path
                                                  : "Removal failed: " + error);
            if (success) {
                guard->m_outputPath = path;
                guard->m_sourcePath = path;
                guard->m_sourceImage.load(path);
                guard->m_paintCanvas->setImage(guard->m_sourceImage);
                guard->m_paintCanvas->fitView();
            }
        });
}

void ImageEditorModal::onRemoveBackground() {
    if (!m_paintCanvas || m_isProcessing)
        return;
    m_isProcessing = true;
    m_statusLabel->setStyleSheet("color: #38bdf8;");
    m_statusLabel->setText("⚡ Sending image to replace background with solid pure black...");

    m_paintCanvas->commitStroke();

    const QString prompt = "Replace the background with solid pure black color (#000000). Keep the main "
                           "subject exactly identical.";

    Services::ImageRequest request;
    request.images << m_sourcePath;
    request.prompt = prompt;
    request.model = m_model.isEmpty() ? "gemini-2.5-flash-image" : m_model;
    request.aspectRatio = m_ratio;
    request.resolution = m_resolution;
    request.nodeTitle = "Image Editor: Remove Background";

    QPointer<ImageEditorModal> guard(this);
    m_taskId = Services::GeminiClient::instance().submitImage(
        request, [guard](bool success, const QString &path, const QString &error) {
            if (!guard)
                return;
            guard->m_taskId.clear();
            guard->m_isProcessing = false;
            guard->m_statusLabel->setText(success ? "Background removal complete: " + path
                                                  : "Removal failed: " + error);
            if (success) {
                guard->m_outputPath = path;
                guard->m_sourcePath = path;
                guard->m_sourceImage.load(path);
                guard->m_paintCanvas->setImage(guard->m_sourceImage);
                guard->m_paintCanvas->fitView();
            }
        });
}

void ImageEditorModal::onRequestModification() {
    QString p = m_promptEdit ? m_promptEdit->text().trimmed() : "";
    if (p.isEmpty()) {
        QMessageBox::warning(this, "Prompt Required", "Please enter a modification description.");
        return;
    }

    if (!m_paintCanvas || m_isProcessing)
        return;
    m_isProcessing = true;
    m_statusLabel->setStyleSheet("color: #38bdf8;");
    m_statusLabel->setText("⚡ Requesting image modifications from Gemini engine...");

    m_paintCanvas->commitStroke();

    QImage composite = m_paintCanvas->sourceImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    {
        QPainter painter(&composite);
        if (!m_paintCanvas->getRasterEdits().isNull()) {
            painter.drawImage(0, 0, m_paintCanvas->getRasterEdits());
        }
    }

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/masks";
    QDir().mkpath(dir);
    const QString tempMarked = dir + "/mod_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
    composite.save(tempMarked, "PNG");

    Services::ImageRequest request;
    request.images << tempMarked;
    request.prompt = p;
    request.model = m_model.isEmpty() ? "gemini-2.5-flash-image" : m_model;
    request.aspectRatio = m_ratio;
    request.resolution = m_resolution;
    request.nodeTitle = "Image Editor: Modification";

    QPointer<ImageEditorModal> guard(this);
    m_taskId = Services::GeminiClient::instance().submitImage(
        request, [guard, tempMarked](bool success, const QString &path, const QString &error) {
            QFile::remove(tempMarked);
            if (!guard)
                return;
            guard->m_taskId.clear();
            guard->m_isProcessing = false;
            guard->m_statusLabel->setText(success ? "Modification complete: " + path
                                                  : "Modification failed: " + error);
            if (success) {
                guard->m_outputPath = path;
                guard->m_sourcePath = path;
                guard->m_sourceImage.load(path);
                guard->m_paintCanvas->setImage(guard->m_sourceImage);
                guard->m_paintCanvas->fitView();
            }
        });
}

void ImageEditorModal::onRunInpaint() {
    QString p = m_promptEdit ? m_promptEdit->text().trimmed() : "";
    if (p.isEmpty()) {
        QMessageBox::warning(this, "Prompt Required", "Please enter an inpainting prompt.");
        return;
    }

    m_statusLabel->setStyleSheet("color: #38bdf8;");
    m_statusLabel->setText("⚡ Sending base image + painted mask to Gemini Image Inpainting engine...");
    m_runInpaintBtn->setEnabled(false);

    m_paintCanvas->commitStroke();
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/masks";
    QDir().mkpath(dir);
    m_maskPath = dir + "/mask_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
    if (!m_paintCanvas->getMask().save(m_maskPath, "PNG")) {
        m_statusLabel->setText("Cannot save selection mask.");
        m_runInpaintBtn->setEnabled(true);
        return;
    }

    Services::ImageRequest request;
    request.images << m_sourcePath;
    request.maskPath = m_maskPath;
    request.prompt = p;
    request.model = m_model;
    request.aspectRatio = m_ratio;
    request.resolution = m_resolution;
    request.nodeTitle = "Mask Editor";

    QPointer<ImageEditorModal> guard(this);
    m_taskId = Services::GeminiClient::instance().submitImage(
        request, [guard](bool success, const QString &path, const QString &error) {
            if (!guard)
                return;
            guard->m_taskId.clear();
            guard->m_runInpaintBtn->setEnabled(true);
            guard->m_statusLabel->setText(success ? "Image edited: " + path : "Editing failed: " + error);
            if (success) {
                guard->m_outputPath = path;
                guard->m_sourcePath = path;
                guard->m_sourceImage.load(path);
                guard->m_paintCanvas->setImage(guard->m_sourceImage);
                guard->m_paintCanvas->fitView();
                guard->m_maskPath.clear();
                guard->m_applied = true;
            }
        });
}

} // namespace UI
