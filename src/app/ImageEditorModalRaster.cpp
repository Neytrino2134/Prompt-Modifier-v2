#include "services/StoragePaths.h"
#include "ImageEditorModal.h"
#include "../pixflow/ui/MainWindow.h"
#include "../pixflow/capture/CaptureOverlayWidget.h"
#include "../pixflow/capture/ScreenCaptureEngine.h"
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QMessageBox>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTimer>
#include <QUuid>

namespace UI {
namespace {
QString saveEditorImage(const QImage& image, QWidget* owner) {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/image-editor";
    const QString path = dir + "/image_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".png";
    QSaveFile file(path);
    if (image.isNull() || !QDir().mkpath(dir) || !file.open(QIODevice::WriteOnly)
        || !image.save(&file, "PNG") || !file.commit()) {
        QMessageBox::warning(owner, "Image Editor", "Не удалось сохранить изображение.");
        return {};
    }
    return path;
}
}

void ImageEditorModal::setupRasterEditor() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    m_editorTabs = new QTabWidget(this);
    m_editorTabs->setObjectName("imageEditorTabs");
    m_editorTabs->setStyleSheet("QTabWidget::pane { border: 1px solid #28374d; } QTabBar::tab { background: #1e293b; color: #94a3b8; padding: 7px 16px; } QTabBar::tab:selected { background: #0284c7; color: white; }");
    layout->addWidget(m_editorTabs, 1);
    auto* rasterPage = new QWidget(m_editorTabs);
    auto* rasterLayout = new QVBoxLayout(rasterPage);
    rasterLayout->setContentsMargins(0, 0, 0, 0);
    m_rasterEditor = new QuickCanvas::MainWindow(rasterPage);
    rasterLayout->addWidget(m_rasterEditor, 1);
    auto* actions = new QHBoxLayout;
    auto* ai = new QPushButton("В AI / маску →", rasterPage);
    ai->setObjectName("sendRasterToAiButton");
    connect(ai, &QPushButton::clicked, this, &ImageEditorModal::sendRasterToAi);
    actions->addWidget(ai);
    actions->addStretch();
    auto* cancel = new QPushButton("Закрыть", rasterPage);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    actions->addWidget(cancel);
    auto* apply = new QPushButton("Применить и закрыть", rasterPage);
    apply->setObjectName("applyRasterButton");
    connect(apply, &QPushButton::clicked, this, &ImageEditorModal::applyRasterAndClose);
    actions->addWidget(apply);
    rasterLayout->addLayout(actions);
    m_editorTabs->addTab(rasterPage, "Редактор / слои");
    m_aiPage = new QWidget(m_editorTabs);
    setupUi();
    auto* back = new QPushButton("← Результат в редактор", m_aiPage);
    back->setObjectName("sendAiToRasterButton");
    m_aiPage->layout()->addWidget(back);
    connect(back, &QPushButton::clicked, this, &ImageEditorModal::sendAiToRaster);
    m_editorTabs->addTab(m_aiPage, "AI / маска");
    if (m_sourceImage.isNull()) m_rasterEditor->newDocument();
    else m_rasterEditor->openImageInNewDocument(m_sourceImage, "Image");
    connect(m_rasterEditor, &QuickCanvas::MainWindow::captureRequested, this, &ImageEditorModal::startScreenCapture);
    connect(m_rasterEditor, &QuickCanvas::MainWindow::fullScreenCaptureRequested, this, [this]() { startCapture(true); });
}

void ImageEditorModal::openImage(const QImage& image, const QString& title) {
    if (image.isNull()) return;
    m_rasterEditor->openImageInNewDocument(image, title);
    m_editorTabs->setCurrentIndex(0);
}

void ImageEditorModal::sendRasterToAi() {
    if (!m_taskId.isEmpty()) return;
    const QImage image = m_rasterEditor->compositeImage();
    const QString path = saveEditorImage(image, this);
    if (path.isEmpty()) return;
    m_sourceImage = image;
    m_sourcePath = path;
    m_paintCanvas->setImage(image);
    m_editorTabs->setCurrentIndex(1);
    m_paintCanvas->fitView();
}

void ImageEditorModal::sendAiToRaster() {
    if (!m_taskId.isEmpty()) return;
    m_paintCanvas->commitStroke();
    openImage(m_paintCanvas->renderComposite(), "AI / mask result");
}

void ImageEditorModal::applyRasterAndClose() {
    if (!m_taskId.isEmpty()) {
        QMessageBox::information(this, "Image Editor", "Дождитесь завершения AI-запроса.");
        return;
    }
    const QString path = saveEditorImage(m_rasterEditor->compositeImage(), this);
    if (path.isEmpty()) return;
    m_outputPath = path;
    m_sourcePath = path;
    m_maskPath.clear(); // The raster result has its own coordinate space.
    m_applied = true;
    accept();
}

void ImageEditorModal::startScreenCapture() { startCapture(false); }

void ImageEditorModal::startCapture(bool fullScreen) {
    if (m_captureInProgress) return;
    m_captureInProgress = true;
    if (!m_screenCapture) {
        m_screenCapture = std::make_unique<QuickCanvas::CaptureOverlayWidget>();
        // The raster editor is also linked into standalone image-contract tests.
        // Request the host's optional clipboard integration through its Qt slot.
        for(auto* window:QApplication::topLevelWidgets())if(window->inherits("App::MainWindow")) {
            QMetaObject::invokeMethod(window,"configureCaptureClipboard",Qt::DirectConnection,
                                     Q_ARG(QuickCanvas::CaptureOverlayWidget*,m_screenCapture.get()));
            break;
        }
        auto restore = [this]() {
            for (const auto& widget : m_captureWindows) if (widget) widget->show();
            m_captureWindows.clear();
            m_captureInProgress = false;
        };
        connect(m_screenCapture.get(), &QuickCanvas::CaptureOverlayWidget::captureCancelled, this, restore);
        connect(m_screenCapture.get(), &QuickCanvas::CaptureOverlayWidget::regionCopied, this,
                [this](const QImage& image) {
                    m_captureInProgress=false; m_captureWindows.clear();
                    QApplication::clipboard()->setImage(image);
                    Services::StoragePaths::saveImage(image, Services::StoragePaths::Category::Screenshots, "screenshot.png");
                });
        connect(m_screenCapture.get(), &QuickCanvas::CaptureOverlayWidget::regionCaptured, this,
                [this, restore](const QImage& image) {
                    restore();
                    show();raise();activateWindow();
                    QString error;
                    const auto path = Services::StoragePaths::saveImage(image, Services::StoragePaths::Category::Screenshots, "screenshot.png", &error);
                    QApplication::clipboard()->setImage(image);
                    if (path.isEmpty()) QMessageBox::warning(this, "Screenshot", error);
                    openImage(image, path.isEmpty() ? "Скриншот" : path);
                });
    }
    // Region capture retains the visible application; fullscreen capture keeps its existing behavior.
    m_captureWindows.clear();
    for (auto* widget : QApplication::topLevelWidgets()) {
        if (fullScreen && widget != m_screenCapture.get() && widget->isVisible()
            && (widget == this || (parentWidget() && widget == parentWidget()->window()) || widget->windowType() == Qt::Dialog)) {
            m_captureWindows.append(widget);
            widget->hide();
        }
    }
    QTimer::singleShot(200, this, [this, fullScreen]() {
        if (!m_captureInProgress) return;
        if (fullScreen) {
            const QImage image = QuickCanvas::ScreenCaptureEngine::capturePrimaryScreen();
            if (image.isNull()) emit m_screenCapture->captureCancelled();
            else emit m_screenCapture->regionCaptured(image);
        } else m_screenCapture->startCapture();
    });
}
}
