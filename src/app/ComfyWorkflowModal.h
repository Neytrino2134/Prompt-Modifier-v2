#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <QDialog>
#include <QString>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QCheckBox>
#include <QComboBox>
#include <QStringList>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPointer>
#include <QNetworkAccessManager>
#include <memory>
#include "../canvas/NodeEntity.h"

namespace UI {

class ComfyWorkflowModal : public QDialog {
    Q_OBJECT

public:
    explicit ComfyWorkflowModal(
        std::shared_ptr<Canvas::NodeEntity> node,
        QWidget* parent = nullptr,
        const QString& owner = {}
    );
    ~ComfyWorkflowModal() override = default;

private slots:
    void onTestConnection();
    void onOpenInBrowser();
    void onImportWorkflow();
    void onValidateWorkflow();
    void onAutoDetectOutputs();
    void onRunWorkflow();
    void onStopWorkflow();
    void onOpenPreviewInViewer();
    void onSaveImageAs();
    void onApplyAndClose();

private:
    void setupUi();
    void loadFromNode();
    void saveToNode();
    void updatePreviewImage(const QString& path);
    void showOutputs(const QStringList& paths);
    void updateWorkflowSummary();
    void setRunningState(bool running);
    void syncTaskState();

    std::shared_ptr<Canvas::NodeEntity> m_node;
    QNetworkAccessManager m_network;
    QString m_activeTaskId;
    QString m_owner;
    QString m_currentOutputPath;
    QStringList m_outputPaths;
    QComboBox* m_outputSelect{nullptr};
    QLineEdit* m_imagePaths[3]{};
    QLineEdit* m_imageNodes[3]{};
    QLineEdit* m_imageInputs[3]{};

    // UI Widgets
    QLineEdit* m_serverUrlEdit{nullptr};
    QLabel* m_serverStatusLabel{nullptr};
    QPushButton* m_testConnBtn{nullptr};
    QPushButton* m_browserBtn{nullptr};

    QLineEdit* m_workflowNameEdit{nullptr};
    QPushButton* m_importBtn{nullptr};
    QLabel* m_workflowSummaryLabel{nullptr};
    QPlainTextEdit* m_workflowJsonEdit{nullptr};

    QLineEdit* m_outputNodesEdit{nullptr};
    QPushButton* m_autoDetectBtn{nullptr};

    QCheckBox* m_useWorkflowPromptCheck{nullptr};
    QLineEdit* m_promptNodeEdit{nullptr};
    QLineEdit* m_promptInputEdit{nullptr};
    QPlainTextEdit* m_customPromptEdit{nullptr};

    QPushButton* m_runBtn{nullptr};
    QPushButton* m_stopBtn{nullptr};
    QLabel* m_statusBadgeLabel{nullptr};
    QLabel* m_errorLabel{nullptr};

    QLabel* m_imagePreviewLabel{nullptr};
    QLabel* m_imageInfoLabel{nullptr};
    QPushButton* m_viewFullBtn{nullptr};
    QPushButton* m_saveAsBtn{nullptr};
};

} // namespace UI
