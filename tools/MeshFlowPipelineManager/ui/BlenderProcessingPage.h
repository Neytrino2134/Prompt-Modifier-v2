#pragma once
#include "modules/BlenderProcessing/BlenderJobStore.h"
#include <QHash>
#include <QJsonObject>
#include <QPointer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QTimer;

namespace MeshFlow {class ToolCall;class ToolDispatcher;}

namespace MeshFlow::Ui {
class ReferencePreview;
class SourceAssetPreview;
// Blender Processing: starts Blender with AI Retopo Toolkit for a pack folder, runs
// Phase 1 + Phase 2 through the toolkit's local agent API and follows the job until
// Blender reports completed or failed. The job is stored, so monitoring resumes after
// MeshFlow restarts.
class BlenderProcessingPage final : public QWidget {
    Q_OBJECT
public:
    explicit BlenderProcessingPage(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    bool isStarting() const;
    // Follows the pipeline Source folder from the window header.
    void setSource(const QString& root);
    // Reads the followed job now instead of at the next tick, so its end is reported
    // before whatever follows it.
    void followNow() {poll();}
    // The chosen pack no longer exists.
    void clearSource();
signals:
    void settingsRequested();
    // The followed pipeline job, on every poll. Blender runs it outside of the core's calls.
    void pipelineObserved(const MeshFlow::Blender::JobRecord& record,const QString& message,double progress);
protected:
    void showEvent(QShowEvent* event) override;
private:
    QWidget* createPackBox();
    QWidget* createWorkerBox();
    QWidget* createCleanupBox();
    ReferencePreview* m_reference=nullptr;
    SourceAssetPreview* m_sourceAssets=nullptr;
    void updateCleanup(bool busy);
    QCheckBox* m_deleteBakes=nullptr;
    void previewCleanup(const QString& mode);
    void confirmCleanup(const QString& source,const QString& mode,const QJsonObject& preview);
    QHash<QString,QPushButton*> m_cleanup;   // mode -> button
    QLabel* m_cleanupText=nullptr;
    // Phase 4 Reexport of a finished pack (blender.assets_reexport)
    QWidget* createReexportBox();
    void updateReexport(bool busy);
    void reexport();
    void followReexport();
    QHash<QString,QCheckBox*> m_reexportFormats;   // FBX / GLB / GLTF / BLEND
    QCheckBox* m_reexportJson=nullptr;
    QCheckBox* m_reexportClear=nullptr;
    QCheckBox* m_reexportRender=nullptr;
    QPushButton* m_reexport=nullptr;
    QLabel* m_reexportText=nullptr;
    QString m_reexportJob;
    QTimer* m_reexportTimer=nullptr;
    QWidget* createPhase2Box();
    Blender::PipelineOptions options() const;
    void setOptions(const Blender::PipelineOptions& options);
    void optionsChanged();
    QWidget* createProductionBox();
    void sourceChanged();
    void updateCheck();
    void refreshWorker();
    void prepare();
    void openPackBlend();
    void applyPackIndex();
    void showReadiness();
    void start();
    void poll();
    void render(const Blender::JobRecord& record,const Blender::Observation& observation);
    void appendLog(const QString& text,const QString& color={});
    void openPath(const QString& path);
    void closeBlender();

    ToolDispatcher& m_dispatcher;
    Blender::JobStore m_store;
    QPointer<ToolCall> m_call;
    int m_agentStarts=0;
    QTimer* m_timer=nullptr;

    QLineEdit* m_source=nullptr;
    QLineEdit* m_asset=nullptr;
    QComboBox* m_format=nullptr;
    QLineEdit* m_blend=nullptr;
    QLabel* m_check=nullptr;
    QPushButton* m_start=nullptr;
    QPushButton* m_prepare=nullptr;
    QPushButton* m_openPackBlend=nullptr;
    QLabel* m_readyChip=nullptr;
    QLabel* m_readyText=nullptr;
    bool m_prepared=false;
    QJsonObject m_phases;                 // Projects::blenderPhases of the chosen pack
    QLabel* m_phase1Chip=nullptr;
    QLabel* m_phase2Chip=nullptr;
    QCheckBox* m_resize=nullptr;
    QWidget* m_resizeOptions=nullptr;
    QDoubleSpinBox* m_resizeHeight=nullptr;
    QPushButton* m_resizeFirst=nullptr;
    QPushButton* m_resizeEach=nullptr;
    bool m_assetEdited=false;
    QStringList m_checkErrors;

    // Start Phase 2 control panel (the toolkit's start dialog)
    QPushButton* m_presetUnreal=nullptr;
    QPushButton* m_presetZbrush=nullptr;
    QWidget* m_highpoly=nullptr;
    QCheckBox* m_skipRebake=nullptr;
    QCheckBox* m_guardHigh=nullptr;
    QPushButton* m_engineFab=nullptr;
    QPushButton* m_engineUnity=nullptr;
    QSpinBox* m_nameIndex=nullptr;
    QSpinBox* m_versionIndex=nullptr;
    QPushButton* m_fbx=nullptr;
    QPushButton* m_glb=nullptr;
    QComboBox* m_lodPreset=nullptr;
    QCheckBox* m_renderLods=nullptr;
    QCheckBox* m_render=nullptr;
    QCheckBox* m_renderDimensions=nullptr;
    QCheckBox* m_tempCleanup=nullptr;
    QCheckBox* m_autosave=nullptr;
    QCheckBox* m_looseParts=nullptr;
    QCheckBox* m_guardHighest=nullptr;
    QCheckBox* m_uvRepair=nullptr;
    QCheckBox* m_fixSource=nullptr;
    QCheckBox* m_resculptBlend=nullptr;
    QPushButton* m_gltf=nullptr;
    QWidget* m_glbRow=nullptr;
    QWidget* m_gltfRow=nullptr;
    QComboBox* m_glbMode=nullptr;
    QComboBox* m_gltfMode=nullptr;
    QCheckBox* m_glbEmbed=nullptr;
    QCheckBox* m_gltfEmbed=nullptr;
    QString m_modesEngine;                // engine whose layouts the mode lists show
    void fillExportModes(const QString& engine);
    QComboBox* m_normalMaps=nullptr;
    QComboBox* m_smoothing=nullptr;
    QLabel* m_stages=nullptr;
    QLabel* m_optionsProblem=nullptr;
    bool m_loadingOptions=false;

    QLabel* m_headerChip=nullptr;
    QLabel* m_blenderPath=nullptr;
    QLabel* m_bridgePath=nullptr;
    QLabel* m_workerChip=nullptr;

    QLabel* m_stateChip=nullptr;
    QLabel* m_message=nullptr;
    QLabel* m_jobTitle=nullptr;
    QProgressBar* m_progress=nullptr;
    QHash<QString,QLabel*> m_fields;
    QLabel* m_result=nullptr;
    QListWidget* m_issues=nullptr;
    QPushButton* m_openBlend=nullptr;
    QPushButton* m_openFolder=nullptr;
    QPushButton* m_phase1Report=nullptr;
    QPushButton* m_phase2Report=nullptr;
    QPushButton* m_managerReport=nullptr;
    QPushButton* m_consoleLog=nullptr;
    QPushButton* m_closeBlender=nullptr;
    QPlainTextEdit* m_log=nullptr;

    QString m_shownJob;
    Blender::JobState m_shownState=Blender::JobState::Launching;
    QString m_lastStage;
    Blender::JobRecord m_record;
};
}
