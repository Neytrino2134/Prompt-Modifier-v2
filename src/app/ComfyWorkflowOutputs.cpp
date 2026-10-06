#include "ComfyWorkflowModalSupport.h"

namespace UI {

void ComfyWorkflowModal::showOutputs(const QStringList &paths) {
    m_outputPaths = paths;
    m_outputSelect->blockSignals(true);
    m_outputSelect->clear();
    for (int i = 0; i < paths.size(); ++i)
        m_outputSelect->addItem(QString("Output %1 — %2").arg(i + 1).arg(QFileInfo(paths[i]).fileName()));
    m_outputSelect->blockSignals(false);
    if (!paths.isEmpty())
        updatePreviewImage(paths.first());
}

void ComfyWorkflowModal::updatePreviewImage(const QString &path) {
    m_currentOutputPath = path;
    if (path.isEmpty() || !QFile::exists(path)) {
        m_imagePreviewLabel->setText("Image file not found on disk");
        m_viewFullBtn->setEnabled(false);
        m_saveAsBtn->setEnabled(false);
        return;
    }

    QImageReader reader(path);
    QSize origSize = reader.size();
    QImage img = reader.read();

    if (!img.isNull()) {
        QPixmap pix = QPixmap::fromImage(img).scaled(m_imagePreviewLabel->size(), Qt::KeepAspectRatio,
                                                     Qt::SmoothTransformation);
        m_imagePreviewLabel->setPixmap(pix);
        m_imageInfoLabel->setText(QString("%1 (%2×%3) — %4 KB")
                                      .arg(QFileInfo(path).fileName())
                                      .arg(origSize.width())
                                      .arg(origSize.height())
                                      .arg(QFileInfo(path).size() / 1024));
        m_viewFullBtn->setEnabled(true);
        m_saveAsBtn->setEnabled(true);
    } else {
        m_imagePreviewLabel->setText("Failed to load image preview");
        m_viewFullBtn->setEnabled(false);
        m_saveAsBtn->setEnabled(false);
    }
}

void ComfyWorkflowModal::onOpenPreviewInViewer() {
    if (!m_currentOutputPath.isEmpty() && QFile::exists(m_currentOutputPath)) {
        auto *viewer = new ImageViewerModal(m_currentOutputPath, this);
        viewer->setAttribute(Qt::WA_DeleteOnClose);
        viewer->show();
    }
}

void ComfyWorkflowModal::onSaveImageAs() {
    if (m_currentOutputPath.isEmpty() || !QFile::exists(m_currentOutputPath))
        return;

    QString savePath =
        QFileDialog::getSaveFileName(this, "Save Output Image", QFileInfo(m_currentOutputPath).fileName(),
                                     "PNG Image (*.png);;JPEG Image (*.jpg);;All Files (*)");
    if (!savePath.isEmpty()) {
        QFile::copy(m_currentOutputPath, savePath);
    }
}

} // namespace UI
