#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QDialog>
#include <QString>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPixmap>
#include <QImage>

namespace ModelViewer { class GlbViewport; }

namespace UI {

class ThreeDViewerModal : public QDialog {
    Q_OBJECT

public:
    explicit ThreeDViewerModal(
        const QString& modelPathOrUrl,
        const QString& previewImagePath = "",
        QWidget* parent = nullptr
    );
    ~ThreeDViewerModal() override = default;

    QString modelPath() const { return m_modelPath; }
    QString previewPath() const { return m_previewPath; }

private slots:
    void onOpenInSystemApp();
    void onExportModel();
    void onCopyUrl();
    void onOpenWeb3DViewer();
    void onSetBackground(const QString& hex);

private:
    void setupUi();

    QString m_modelPath;
    QString m_previewPath;
    QString m_currentBg{"#383a3e"};

    ModelViewer::GlbViewport* m_viewport{nullptr};
    QLabel* m_infoLabel{nullptr};
    QLabel* m_sizeLabel{nullptr};
    QPushButton* m_openSystemBtn{nullptr};
    QPushButton* m_exportBtn{nullptr};
    QPushButton* m_copyUrlBtn{nullptr};
    QPushButton* m_webViewerBtn{nullptr};
};

} // namespace UI
