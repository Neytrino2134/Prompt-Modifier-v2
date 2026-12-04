#pragma once
#include "core/ToolDispatcher.h"
#include <QJsonObject>
#include <QPointer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QListWidget;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QTabWidget;

namespace MeshFlow::Ui {
class MotionGalleryPanel;
// Media Gallery stage, between Package Builder and Marketplace Publishing. The pack box on top is
// shared by two tabs:
//  - "MeshFlow Motion" (default, MotionGalleryPanel): the gallery is rendered by MeshFlow Motion into
//    <pack>/Output/MediaGallery/FAB (motion.* tools); Fab uploads it when it exists.
//  - "Manual (Photoshop)" (legacy): pack -> copy renders into the Photoshop templates' folders -> open the
//    PSD templates -> manual gallery work -> copy the exported gallery into <pack>/MediaGallery/FAB (media.* tools).
// Every step runs a tool through the ToolDispatcher.
class MediaGalleryPage final : public QWidget {
    Q_OBJECT
public:
    explicit MediaGalleryPage(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    bool isBusy() const;
public slots:
    // The pack chosen in Package Builder becomes the pack here (Browse can pick another one).
    void followPackageBuilder(const QString& packRoot);
    void refresh();
signals:
    void settingsRequested();
    // A step needs a pack but the pipeline Source folder is empty or missing.
    void packFolderRequested();
protected:
    void showEvent(QShowEvent* event) override;
private:
    QWidget* createManualTab();
    QWidget* createPackBox();
    QWidget* createEnvironmentBox();
    QWidget* createStepsBox();
    QWidget* createProgressBox();
    QWidget* createResultsBox();
    QString resultsFolder() const;
    void reloadResults();
    void loadNextThumbnails();
    void openImage(const QString& path);
    void setPack(const QString& packRoot);
    void choosePack();
    void runStep(const QString& toolId,const QString& title);
    void setBusy(bool busy);
    void appendLog(LogLevel level,const QString& message);
    void openFolder(const QString& folder,const QString& missingText);
    QString packRoot() const;

    ToolDispatcher& m_dispatcher;
    QPointer<ToolCall> m_call;
    QJsonObject m_state;   // last media.inspect_pack result

    QTabWidget* m_tabs=nullptr;
    MotionGalleryPanel* m_motion=nullptr;
    QLabel* m_chip=nullptr;
    QLineEdit* m_pack=nullptr;
    QPushButton* m_browse=nullptr;
    QLabel* m_renders=nullptr;
    QLabel* m_unrealRenders=nullptr;
    QLabel* m_galleryFolder=nullptr;
    QLabel* m_photoshop=nullptr;
    QLabel* m_galleryTemplate=nullptr;
    QLabel* m_assetsTemplate=nullptr;
    QLabel* m_tempRenders=nullptr;
    QLabel* m_tempUnreal=nullptr;
    QLabel* m_results=nullptr;
    QLabel* m_problems=nullptr;
    QComboBox* m_resultsSource=nullptr;
    QListWidget* m_grid=nullptr;
    QCheckBox* m_showSubfolders=nullptr;
    QLabel* m_gridInfo=nullptr;
    QLabel* m_meshInfo=nullptr;   // LOD preset / LOD count of the MeshInfo the Photoshop templates read
    QString m_gridFolder;
    QStringList m_thumbQueue;   // absolute paths still waiting for a thumbnail
    int m_thumbGeneration=0;
    QPushButton* m_copyAssets=nullptr;
    QPushButton* m_openTemplates=nullptr;
    QPushButton* m_openResults=nullptr;
    QPushButton* m_collect=nullptr;
    QPushButton* m_openGallery=nullptr;
    QPushButton* m_cancel=nullptr;
    QCheckBox* m_removeStale=nullptr;
    QProgressBar* m_progress=nullptr;
    QLabel* m_current=nullptr;
    QPlainTextEdit* m_log=nullptr;
};
}
