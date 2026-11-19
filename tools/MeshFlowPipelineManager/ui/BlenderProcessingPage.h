#pragma once
#include "modules/BlenderProcessing/BlenderJobStore.h"
#include <QHash>
#include <QPointer>
#include <QWidget>

class QComboBox;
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
// Blender Processing: starts Blender with AI Retopo Toolkit for a pack folder, runs
// Phase 1 + Phase 2 through the toolkit's local agent API and follows the job until
// Blender reports completed or failed. The job is stored, so monitoring resumes after
// MeshFlow restarts.
class BlenderProcessingPage final : public QWidget {
    Q_OBJECT
public:
    explicit BlenderProcessingPage(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    bool isStarting() const;
signals:
    void settingsRequested();
protected:
    void showEvent(QShowEvent* event) override;
private:
    QWidget* createPackBox();
    QWidget* createWorkerBox();
    QWidget* createProductionBox();
    void chooseSource();
    void sourceChanged();
    void updateCheck();
    void refreshWorker();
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
    QLabel* m_blend=nullptr;
    QLabel* m_check=nullptr;
    QPushButton* m_start=nullptr;
    bool m_assetEdited=false;
    QStringList m_checkErrors;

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
    QPushButton* m_consoleLog=nullptr;
    QPushButton* m_closeBlender=nullptr;
    QPlainTextEdit* m_log=nullptr;

    QString m_shownJob;
    Blender::JobState m_shownState=Blender::JobState::Launching;
    QString m_lastStage;
    Blender::JobRecord m_record;
};
}
