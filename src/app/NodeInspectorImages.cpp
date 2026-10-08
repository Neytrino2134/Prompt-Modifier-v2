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

void NodeInspectorDialog::onBrowseSlotA() {
    QString file = QFileDialog::getOpenFileName(this, "Select Slot A Image", Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
                                                "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
    if (!file.isEmpty()) {
        if (m_pathAEdit)
            m_pathAEdit->setText(file);
        updatePreviewA(file);
    }
}

void NodeInspectorDialog::onPasteSlotA() {
    const QClipboard *clipboard = QGuiApplication::clipboard();
    const QMimeData *mimeData = clipboard->mimeData();
    if (mimeData && mimeData->hasImage()) {
        QImage img = qvariant_cast<QImage>(mimeData->imageData());
        QString tempPath =
            QString("%1/temp_slot_a_%2.png").arg(QDir::tempPath()).arg(QDateTime::currentMSecsSinceEpoch());
        img.save(tempPath);
        if (m_pathAEdit)
            m_pathAEdit->setText(tempPath);
        updatePreviewA(tempPath);
    } else if (mimeData && mimeData->hasText()) {
        QString path = mimeData->text().trimmed();
        if (QFileInfo::exists(path)) {
            if (m_pathAEdit)
                m_pathAEdit->setText(path);
            updatePreviewA(path);
        }
    }
}

void NodeInspectorDialog::onClearSlotA() {
    if (m_pathAEdit)
        m_pathAEdit->clear();
    if (m_previewALabel)
        m_previewALabel->setText("Slot A Empty");
}

void NodeInspectorDialog::onBrowseSlotB() {
    QString file = QFileDialog::getOpenFileName(this, "Select Slot B Image", Services::StoragePaths::directory(Services::StoragePaths::Category::Images),
                                                "Images (*.png *.jpg *.jpeg *.webp *.bmp)");
    if (!file.isEmpty()) {
        if (m_pathBEdit)
            m_pathBEdit->setText(file);
        updatePreviewB(file);
    }
}

void NodeInspectorDialog::onPasteSlotB() {
    const QClipboard *clipboard = QGuiApplication::clipboard();
    const QMimeData *mimeData = clipboard->mimeData();
    if (mimeData && mimeData->hasImage()) {
        QImage img = qvariant_cast<QImage>(mimeData->imageData());
        QString tempPath =
            QString("%1/temp_slot_b_%2.png").arg(QDir::tempPath()).arg(QDateTime::currentMSecsSinceEpoch());
        img.save(tempPath);
        if (m_pathBEdit)
            m_pathBEdit->setText(tempPath);
        updatePreviewB(tempPath);
    } else if (mimeData && mimeData->hasText()) {
        QString path = mimeData->text().trimmed();
        if (QFileInfo::exists(path)) {
            if (m_pathBEdit)
                m_pathBEdit->setText(path);
            updatePreviewB(path);
        }
    }
}

void NodeInspectorDialog::onClearSlotB() {
    if (m_pathBEdit)
        m_pathBEdit->clear();
    if (m_previewBLabel)
        m_previewBLabel->setText("Slot B Empty");
}

void NodeInspectorDialog::updatePreviewA(const QString &path) {
    if (!m_previewALabel || path.isEmpty())
        return;
    QPixmap pix(path);
    if (!pix.isNull()) {
        m_previewALabel->setPixmap(pix.scaled(160, 90, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    } else {
        m_previewALabel->setText(QString("Invalid image: %1").arg(QFileInfo(path).fileName()));
    }
}

void NodeInspectorDialog::updatePreviewB(const QString &path) {
    if (!m_previewBLabel || path.isEmpty())
        return;
    QPixmap pix(path);
    if (!pix.isNull()) {
        m_previewBLabel->setPixmap(pix.scaled(160, 90, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    } else {
        m_previewBLabel->setText(QString("Invalid image: %1").arg(QFileInfo(path).fileName()));
    }
}

} // namespace UI
