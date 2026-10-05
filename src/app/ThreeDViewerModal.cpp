#include "ThreeDViewerModal.h"
#include <QFileInfo>
#include <QDesktopServices>
#include <QUrl>
#include <QFileDialog>
#include <QGuiApplication>
#include <QClipboard>
#include <QMessageBox>
#include <QFrame>
#include <QSaveFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include "services/GlbModelLoader.h"
#include <memory>

namespace UI {

ThreeDViewerModal::ThreeDViewerModal(
    const QString& modelPathOrUrl,
    const QString& previewImagePath,
    QWidget* parent
) : QDialog(parent), m_modelPath(modelPathOrUrl), m_previewPath(previewImagePath) {
    setWindowTitle("3D Asset Viewer & Inspector — .GLB / .OBJ");
    resize(880, 680);
    setMinimumSize(640, 480);
    setStyleSheet(
        "QDialog { background-color: #0f172a; color: #e2e8f0; font-family: 'Segoe UI', sans-serif; }"
        "QPushButton { background-color: #1e293b; color: #f8fafc; border: 1px solid #334155; border-radius: 6px; padding: 6px 14px; font-weight: 600; font-size: 12px; }"
        "QPushButton:hover { background-color: #0284c7; border-color: #38bdf8; color: #ffffff; }"
        "QPushButton:pressed { background-color: #0369a1; }"
        "QPushButton#primaryBtn { background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #0284c7, stop:1 #06b6d4); color: #ffffff; border: none; font-weight: bold; }"
        "QPushButton#primaryBtn:hover { background-color: #0ea5e9; }"
        "QLabel { color: #94a3b8; font-size: 12px; }"
    );
    setupUi();
}

void ThreeDViewerModal::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(12);

    // Top Controls Bar (Background color swatches and model info)
    auto* topBar = new QWidget(this);
    auto* topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(10);

    topLayout->addWidget(new QLabel("Background:", topBar));

    const QStringList presets = { "#1e293b", "#0f172a", "#000000", "#374151", "#f8fafc" };
    for (const QString& hex : presets) {
        auto* btn = new QPushButton(topBar);
        btn->setFixedSize(22, 22);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setStyleSheet(QString("background-color: %1; border: 1px solid #475569; border-radius: 11px;").arg(hex));
        connect(btn, &QPushButton::clicked, this, [this, hex]() { onSetBackground(hex); });
        topLayout->addWidget(btn);
    }

    topLayout->addStretch(1);

    // File name and info
    QFileInfo fi(m_modelPath);
    QString name = fi.fileName();
    if (name.isEmpty()) name = m_modelPath;

    m_infoLabel = new QLabel(QString("Asset: <b>%1</b>").arg(name.toHtmlEscaped()), topBar);
    m_infoLabel->setStyleSheet("color: #38bdf8; font-size: 12px;");
    topLayout->addWidget(m_infoLabel);

    if (fi.exists()) {
        const double mb = double(fi.size()) / (1024.0 * 1024.0);
        m_sizeLabel = new QLabel(QString("(%1 MB)").arg(QString::number(mb, 'f', 2)), topBar);
        topLayout->addWidget(m_sizeLabel);
    }

    mainLayout->addWidget(topBar);

    // Main 3D Viewport Box
    auto* viewportBox = new QFrame(this);
    viewportBox->setStyleSheet(QString("background-color: %1; border: 1px solid #334155; border-radius: 8px;").arg(m_currentBg));
    auto* viewportLayout = new QVBoxLayout(viewportBox);
    viewportLayout->setContentsMargins(16, 16, 16, 16);

    m_imageLabel = new QLabel(viewportBox);
    m_imageLabel->setAlignment(Qt::AlignCenter);
    viewportLayout->addWidget(m_imageLabel, 1);

    mainLayout->addWidget(viewportBox, 1);

    // Bottom Action Bar
    auto* bottomBar = new QWidget(this);
    auto* bottomLayout = new QHBoxLayout(bottomBar);
    bottomLayout->setContentsMargins(0, 0, 0, 0);
    bottomLayout->setSpacing(10);

    m_openSystemBtn = new QPushButton("🖥️ Open in 3D App", bottomBar);
    m_openSystemBtn->setObjectName("primaryBtn");
    connect(m_openSystemBtn, &QPushButton::clicked, this, &ThreeDViewerModal::onOpenInSystemApp);
    bottomLayout->addWidget(m_openSystemBtn);

    m_exportBtn = new QPushButton("💾 Export GLB / Save As...", bottomBar);
    connect(m_exportBtn, &QPushButton::clicked, this, &ThreeDViewerModal::onExportModel);
    bottomLayout->addWidget(m_exportBtn);

    m_copyUrlBtn = new QPushButton("📋 Copy Model URL", bottomBar);
    connect(m_copyUrlBtn, &QPushButton::clicked, this, &ThreeDViewerModal::onCopyUrl);
    bottomLayout->addWidget(m_copyUrlBtn);

    m_webViewerBtn = new QPushButton("🌐 Web 3D Viewer", bottomBar);
    connect(m_webViewerBtn, &QPushButton::clicked, this, &ThreeDViewerModal::onOpenWeb3DViewer);
    bottomLayout->addWidget(m_webViewerBtn);

    bottomLayout->addStretch(1);

    auto* closeBtn = new QPushButton("Close", bottomBar);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    bottomLayout->addWidget(closeBtn);

    mainLayout->addWidget(bottomBar);

    updatePreview();
}

void ThreeDViewerModal::onSetBackground(const QString& hex) {
    m_currentBg = hex;
    if (m_imageLabel && m_imageLabel->parentWidget()) {
        m_imageLabel->parentWidget()->setStyleSheet(
            QString("background-color: %1; border: 1px solid #334155; border-radius: 8px;").arg(m_currentBg)
        );
    }
    if (m_previewPath.isEmpty() || !QFile::exists(m_previewPath)) {
        updatePreview();
    }
}

void ThreeDViewerModal::updatePreview() {
    if (!m_previewPath.isEmpty() && QFile::exists(m_previewPath)) {
        QPixmap pm(m_previewPath);
        if (!pm.isNull()) {
            m_imageLabel->setPixmap(pm.scaled(640, 480, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            return;
        }
    }

    if (!m_modelPath.isEmpty()) {
        auto mesh = Services::GlbModelLoader::instance().loadModel(m_modelPath);
        if (mesh && !mesh->triangles.empty()) {
            Services::GlbRenderOptions opt;
            opt.width = 640;
            opt.height = 480;
            opt.yaw = 25.0f;
            opt.pitch = 15.0f;
            opt.distance = 2.5f;
            opt.wireframe = false;
            opt.backgroundColor = QColor(m_currentBg);
            QImage rendered = Services::GlbModelLoader::renderMesh(*mesh, opt);
            if (!rendered.isNull()) {
                m_imageLabel->setPixmap(QPixmap::fromImage(rendered));
                return;
            }
        }
    }

    // Default 3D Asset illustration
    m_imageLabel->setText("<b>📦 3D Model Asset Ready</b><br><br>" + m_modelPath.toHtmlEscaped() + "<br><br><span style='color: #64748b;'>Click 'Open in 3D App' to inspect in full interactive 3D with turntable lighting.</span>");
}

void ThreeDViewerModal::onOpenInSystemApp() {
    if (m_modelPath.startsWith("http://") || m_modelPath.startsWith("https://")) {
        QDesktopServices::openUrl(QUrl(m_modelPath));
    } else if (QFile::exists(m_modelPath)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_modelPath));
    } else {
        QMessageBox::warning(this, "File Not Found", "3D model file does not exist locally: " + m_modelPath);
    }
}

void ThreeDViewerModal::onExportModel() {
    if (m_modelPath.isEmpty()) return;
    QString target = QFileDialog::getSaveFileName(this, "Save 3D Model Asset", "model.glb", "3D Models (*.glb *.gltf *.obj)");
    if(target.isEmpty())return;
    auto output=std::make_shared<QSaveFile>(target);
    if(!output->open(QIODevice::WriteOnly)){QMessageBox::warning(this,"Export failed",output->errorString());return;}
    if(QFile::exists(m_modelPath)){
        QFile source(m_modelPath);bool ok=source.open(QIODevice::ReadOnly);
        while(ok && !source.atEnd()){const auto chunk=source.read(1024*1024);if(source.error()!=QFileDevice::NoError || output->write(chunk)!=chunk.size()){ok=false;break;}}
        if(!ok || !output->commit()){QMessageBox::warning(this,"Export failed","Cannot read or save the model. Existing destination was preserved.");return;}
        QMessageBox::information(this,"Exported","Saved 3D model to:\n"+target);return;
    }
    const QUrl url(m_modelPath);
    if(url.scheme()!="https" && url.scheme()!="http"){QMessageBox::warning(this,"Export failed","Model file is missing or URL is invalid.");return;}
    auto* network=new QNetworkAccessManager(this);QNetworkRequest request(url);request.setTransferTimeout(60000);
    auto* reply=network->get(request);auto failure=std::make_shared<QString>();m_exportBtn->setEnabled(false);m_exportBtn->setText("Downloading model...");
    const auto consume=[reply,output,failure]{const auto chunk=reply->readAll();if(output->size()+chunk.size()>512LL*1024*1024 || output->write(chunk)!=chunk.size()){*failure="Download exceeds 512 MB or destination write failed.";reply->abort();}};
    connect(reply,&QNetworkReply::readyRead,this,consume);
    connect(reply,&QNetworkReply::finished,this,[this,reply,network,output,failure,target,consume]{
        consume();m_exportBtn->setEnabled(true);m_exportBtn->setText("Export GLB / Save As...");
        if(reply->error()!=QNetworkReply::NoError || !failure->isEmpty() || output->size()==0 || !output->commit()){
            output->cancelWriting();QMessageBox::warning(this,"Export failed",failure->isEmpty()?"Model download or save failed: "+reply->errorString():*failure);
        }else QMessageBox::information(this,"Exported","Saved 3D model to:\n"+target);
        network->deleteLater();
    });
}

void ThreeDViewerModal::onCopyUrl() {
    QGuiApplication::clipboard()->setText(m_modelPath);
    QMessageBox::information(this, "Copied", "3D Model path/URL copied to clipboard.");
}

void ThreeDViewerModal::onOpenWeb3DViewer() {
    if (m_modelPath.startsWith("http://") || m_modelPath.startsWith("https://")) {
        const QString viewerUrl = "https://gltf-viewer.donmccurdy.com/#model=" + QUrl::toPercentEncoding(m_modelPath);
        QDesktopServices::openUrl(QUrl(viewerUrl));
    } else {
        QDesktopServices::openUrl(QUrl("https://modelviewer.dev/editor/"));
    }
}

} // namespace UI
