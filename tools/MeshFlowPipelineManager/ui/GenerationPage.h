#pragma once
#include "core/ToolDispatcher.h"
#include <QElapsedTimer>
#include <QJsonObject>
#include <QMap>
#include <QPointer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTabWidget;
class QTableWidget;
namespace ModelViewer { class GlbViewport; }

namespace MeshFlow::Ui {
class TripoViewTile;
class SourceAssetPreview;

// AI 3D Generation: the Publisher Assistant's Tripo AI tab inside MeshFlow, working on the
// pipeline's Source pack. Queue: the pack preset (assets, four views, previews). Single: any
// images. Every action runs a tripo.* tool, the same ones agents use.
class GenerationPage final : public QWidget {
    Q_OBJECT
public:
    explicit GenerationPage(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    bool isBusy() const {return m_call!=nullptr;}
    void followPackageBuilder(const QString& packRoot);
signals:
    void packFolderRequested();
protected:
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
private:
    QWidget* createToolbar();
    QWidget* createQueueTab();
    QWidget* createSingleTab();
    QWidget* createPreview();
    QWidget* createProgress();
    void reload();                         // reads the preset and fills the table
    void showAsset();                      // the current asset's tiles and preview
    void showPreview(const QString& image,const QString& caption);
    void placePreview();
    void edit(QJsonObject changes);        // tripo.preset_edit
    QJsonObject currentAsset() const;
    void chooseView(const QString& view,const QPoint& pos);
    void setSingleImage(const QString& view,const QString& path);
    void updateSingle();
    void generate(bool nextOnly);
    void download(const QString& action);
    void singleRun(bool create);
    void run(const QString& tool,const QJsonObject& args,const QString& title);
    void mirror(ToolCall* call,const QString& title);
    void setBusy(bool busy);
    void updateButtons();
    void appendLog(LogLevel level,const QString& message);

    ToolDispatcher& m_dispatcher;
    QPointer<ToolCall> m_call;
    QString m_pack;
    QJsonObject m_data;                    // tripo.preset_get
    QString m_currentFolder,m_currentView="front",m_previewPath;
    bool m_filling=false,m_stale=true;
    QElapsedTimer m_lastReload;

    QLabel* m_chip=nullptr;
    QLabel* m_summary=nullptr;
    QLabel* m_connection=nullptr;
    QPushButton *m_check=nullptr,*m_load=nullptr,*m_rescan=nullptr,*m_open=nullptr,*m_import=nullptr;
    QTabWidget* m_tabs=nullptr;
    QTableWidget* m_table=nullptr;
    QPushButton *m_all=nullptr,*m_none=nullptr,*m_fresh=nullptr;
    QMap<QString,TripoViewTile*> m_tiles,m_singleTiles;
    QLabel* m_assetTitle=nullptr;
    QComboBox* m_model=nullptr;
    QSpinBox* m_credits=nullptr;
    QSpinBox* m_count=nullptr;
    QCheckBox* m_autoExport=nullptr;
    QPushButton *m_generate=nullptr,*m_generateNext=nullptr,*m_download=nullptr,*m_redownload=nullptr,*m_readiness=nullptr,*m_forget=nullptr;
    QComboBox* m_singleMode=nullptr;
    QLineEdit* m_singleName=nullptr;
    QLineEdit* m_singleFolder=nullptr;
    QLineEdit* m_modelId=nullptr;
    QMap<QString,QString> m_singleImages;
    QMap<QString,bool> m_singleEnabled;
    QPushButton *m_take=nullptr,*m_upload=nullptr,*m_create=nullptr,*m_fetch=nullptr,*m_clearSingle=nullptr;
    QLabel* m_image=nullptr;
    QLabel* m_caption=nullptr;
    QImage m_picture;
    QTabWidget* m_preview=nullptr;
    ModelViewer::GlbViewport* m_viewport=nullptr;
    SourceAssetPreview* m_media=nullptr;   // "3D media" tab, shared with Blender Processing
    QProgressBar* m_progress=nullptr;
    QLabel* m_current=nullptr;
    QLabel* m_tasks=nullptr;
    QPushButton* m_stop=nullptr;
    QPlainTextEdit* m_log=nullptr;
};
}
