#pragma once
#include "ImageDecodeCache.h"
#include "PromptModifierBridgeClient.h"
#include <QFileSystemWatcher>
#include <QMainWindow>
#include <QTimer>

class QLabel;
class QListWidget;
class QSlider;
class QStackedWidget;
class QToolButton;
class QFrame;
class QAction;
class QPropertyAnimation;

namespace UI {class ImageViewerCanvas;}

namespace ImageViewerApp {
class ImageViewerWindow final:public QMainWindow {
    Q_OBJECT
public:
    explicit ImageViewerWindow(QWidget* parent=nullptr);
    // Opens a file (browsing its folder) or a folder (starting at its first image).
    void openPath(const QString& path);

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* object,QEvent* event) override;
    bool nativeEvent(const QByteArray& eventType,void* message,qintptr* result) override;

private:
    void buildUi();
    QWidget* buildToolbar();
    void buildActions();
    void setFolder(const QString& folder,const QString& select);
    void rebuildFilmstrip();
    void showIndex(int index);
    void step(int delta);
    void applyImage(const QImage& image,const QString& error);
    void prefetch();
    void requestVisibleThumbnails();
    void updateZoom(double zoom);
    void updateInfo();
    void reloadFolder();
    void sendToPromptModifier(const QString& target,bool wholeFolder=false);
    void setSending(bool sending);
    void sendCommand(const QString& action);
    void applyPanelVisibility();
    void toggleFullScreen();
    void toggleMaximized();
    void setCleanView(bool clean);
    void setPinned(bool pinned);
    void cycleWindowSize();
    void stepWindowPlacement(int direction);
    bool isDragArea(QWidget* area,QPoint local) const;
    bool handleWindowDrag(QWidget* area,QEvent* event);
    void setFilmstripOverlay(bool overlay);
    void revealFilmstrip(bool show);
    void updateFilmstripReveal();
    void setFilmstripVisible(bool visible);
    void copyImage();
    void copyPath();
    void revealInExplorer();
    void openFileDialog();
    void registerInExplorer();
    void unregisterFromExplorer();
    void updateRegistrationBanner();
    void showStatus(const QString& message,int timeout=5000);
    QString currentPath() const;

    ImageDecodeCache m_decoder;
    PromptModifierBridgeClient m_bridge;
    QFileSystemWatcher m_watcher;
    QTimer m_reloadTimer,m_thumbnailTimer;

    QString m_folder;
    QStringList m_files;
    QHash<QString,int> m_rows;
    int m_index=-1;
    int m_lastStep=1;
    QImage m_image;
    QString m_error;

    QWidget* m_header=nullptr;
    class ViewerTitleBar* m_titleBar=nullptr;
    QWidget* m_toolbar=nullptr;
    QFrame* m_banner=nullptr;
    QStackedWidget* m_stack=nullptr;
    UI::ImageViewerCanvas* m_canvas=nullptr;
    QListWidget* m_filmstrip=nullptr;
    QSlider* m_zoomSlider=nullptr;
    QLabel* m_zoomLabel=nullptr;
    QLabel* m_indexLabel=nullptr;
    QLabel* m_dimensionsLabel=nullptr;
    QLabel* m_sizeLabel=nullptr;
    QList<QToolButton*> m_sendButtons;
    QAction* m_filmstripAction=nullptr;
    QAction* m_fullScreenAction=nullptr;
    bool m_filmstripVisible=true;
    bool m_wasMaximized=false;
    bool m_cleanView=false;
    bool m_pinned=false;
    int m_sizePreset=0;
    // Caption/toolbar drag: armed on press, becomes a system move once the cursor travels.
    bool m_dragArmed=false;
    QPoint m_dragPressGlobal;
    // Wheel over the thumbnail strip pages images; partial touchpad deltas accumulate.
    int m_wheelAccumulator=0;
    // Full screen: the strip leaves the layout and slides up over the image on hover.
    QPropertyAnimation* m_stripAnimation=nullptr;
    QTimer m_revealTimer;
    bool m_filmstripOverlay=false;
    bool m_stripShown=false;
};
}
