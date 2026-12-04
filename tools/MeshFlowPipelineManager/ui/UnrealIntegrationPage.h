#pragma once
#include "core/ToolDispatcher.h"
#include <QJsonObject>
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
class QTableWidget;

namespace MeshFlow::Ui {
// Unreal Integration stage: drives the MESHFLOW Asset Pack Pipeline plugin in Unreal Editor over
// Unreal MCP. The Quick Start box mirrors the plugin's own Quick Start options; every step runs an
// unreal.* tool. Output: <pack>/!Unreal/FinalProject (UE project ZIP, renders, UEFN Source).
class UnrealIntegrationPage final : public QWidget {
    Q_OBJECT
public:
    explicit UnrealIntegrationPage(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    bool isBusy() const {return m_call!=nullptr;}
public slots:
    void followPackageBuilder(const QString& packRoot);
    void refresh();
signals:
    // A step needs a pack but the pipeline Source folder is empty or missing.
    void packFolderRequested();
protected:
    void showEvent(QShowEvent* event) override;
private:
    QWidget* createPackBox();
    QWidget* createQuickStartBox();
    QWidget* createConnectionBox();
    QWidget* createStepsBox();
    QWidget* createExportsBox();
    QWidget* createTexturesBox();
    void showTextures(const QJsonObject& status);
    QWidget* createProgressBox();
    void loadSettings();
    void saveSettings();
    void setPack(const QString& packRoot);
    void choosePack();
    void chooseUefnProject();
    QString packRoot() const;
    void runSteps(const QStringList& steps);
    void runNext();
    bool confirm(const QString& step);
    void showReadiness(const QJsonObject& info,const QString& error);
    void showExports(const QJsonObject& info);
    void setBusy(bool busy);
    void appendLog(LogLevel level,const QString& message);

    ToolDispatcher& m_dispatcher;
    QPointer<ToolCall> m_call;
    QStringList m_queue;
    QJsonObject m_readiness;
    QJsonObject m_exports;
    bool m_loading=false;

    QLabel* m_chip=nullptr;
    QLineEdit* m_pack=nullptr;
    QPushButton* m_browse=nullptr;
    QLabel* m_sources=nullptr;
    // Textures: one status line per map and a table per asset
    QList<QLabel*> m_mapMarks;
    QList<QLabel*> m_mapNotes;
    QLabel* m_textureNote=nullptr;
    QPushButton* m_perAsset=nullptr;
    QTableWidget* m_textureTable=nullptr;
    QLabel* m_latestUe=nullptr;
    QLabel* m_latestUefn=nullptr;
    // Quick Start
    QComboBox* m_format=nullptr;
    QComboBox* m_variants=nullptr;
    QCheckBox* m_smartNormals=nullptr;
    QCheckBox* m_imgOverview=nullptr;
    QCheckBox* m_imgMid=nullptr;
    QCheckBox* m_imgLow=nullptr;
    QCheckBox* m_imgLods=nullptr;
    QCheckBox* m_imgSelected=nullptr;
    QSpinBox* m_lod=nullptr;
    QCheckBox* m_wireframe=nullptr;
    QCheckBox* m_collision=nullptr;
    QCheckBox* m_diagOverview=nullptr;
    QCheckBox* m_diagMid=nullptr;
    QCheckBox* m_diagLow=nullptr;
    QCheckBox* m_finalize=nullptr;
    QCheckBox* m_video=nullptr;
    QCheckBox* m_videoMid=nullptr;
    QCheckBox* m_videoLow=nullptr;
    QComboBox* m_videoAspect=nullptr;
    QComboBox* m_videoResolution=nullptr;
    QSpinBox* m_videoFps=nullptr;
    QSpinBox* m_videoSeconds=nullptr;
    QComboBox* m_videoDirection=nullptr;
    QLineEdit* m_ffmpeg=nullptr;
    QPushButton* m_renderVideo=nullptr;
    QLineEdit* m_uefnProject=nullptr;
    // Connection
    QSpinBox* m_uePort=nullptr;
    QSpinBox* m_uefnPort=nullptr;
    QLabel* m_ueState=nullptr;
    QLabel* m_ueProject=nullptr;
    QLabel* m_activeJob=nullptr;
    QLabel* m_uefnState=nullptr;
    // Steps
    QList<QPushButton*> m_stepButtons;
    QPushButton* m_runAll=nullptr;
    QCheckBox* m_includeUefn=nullptr;
    QTableWidget* m_exportTable=nullptr;
    QPushButton* m_cancel=nullptr;
    QProgressBar* m_progress=nullptr;
    QLabel* m_current=nullptr;
    QLabel* m_tasks=nullptr;     // the running workflow's task list with its counters
    QPlainTextEdit* m_log=nullptr;
};
}
