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
class QTableWidget;

namespace MeshFlow::Ui {
// Marketplace Publishing stage: fills a Fab listing through the FAB Publisher Assistant
// Chrome extension (Agent Bridge). Edit mode works on the listing open in Chrome; create mode
// (new listing with ZIP uploads) is the next stage. Every step runs a market.* tool.
class MarketplacePage final : public QWidget {
    Q_OBJECT
public:
    explicit MarketplacePage(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    bool isBusy() const {return m_call!=nullptr;}
public slots:
    void followPackageBuilder(const QString& packRoot);
    void refresh();            // local Output inventory
    void checkConnection();    // step 1
signals:
    void settingsRequested();
    // A step needs a pack but the pipeline Source folder is empty or missing.
    void packFolderRequested();
protected:
    void showEvent(QShowEvent* event) override;
private:
    QWidget* createPackBox();
    QWidget* createBridgeBox();
    QWidget* createStepsBox();
    QWidget* createFormatsBox();
    QWidget* createUploadBox();     // Upload to Fab: sub-steps with their state from FabUpload.json
    void updateUpload();
    void runUploadStep(const QString& step);
    QWidget* createProgressBox();
    void setPack(const QString& packRoot);
    void choosePack();
    QString packRoot() const;
    // Runs the steps one after another; stops at the first failure.
    void runSteps(const QStringList& steps);
    void runNext();
    bool confirmPageChange(const QStringList& steps);
    void startBridge();
    void replaceFormatFile(const QString& format);   // "Replace on Fab" of one formats row
    void submitForReview();                          // step 6, confirmed here and in the side panel
    void showInstructions();
    void showStatus(const QJsonObject& info,const QString& error);
    void updateFormats();
    void setBusy(bool busy);
    void appendLog(LogLevel level,const QString& message);

    ToolDispatcher& m_dispatcher;
    QPointer<ToolCall> m_call;
    QStringList m_queue;
    QJsonObject m_inventory;   // market.inspect_output
    QJsonObject m_status;      // market.bridge_status data
    QJsonObject m_fillResults; // format -> {updated, issues}
    QJsonObject m_fileResults; // format -> {ok, text} of Replace on Fab

    QLabel* m_chip=nullptr;
    QLineEdit* m_pack=nullptr;
    QPushButton* m_browse=nullptr;
    QLabel* m_output=nullptr;
    QLabel* m_reports=nullptr;
    QLabel* m_gallery=nullptr;
    QLabel* m_bridgeState=nullptr;
    QLabel* m_bridgePort=nullptr;
    QLabel* m_page=nullptr;
    QLabel* m_product=nullptr;
    QLabel* m_titleCheck=nullptr;
    QPushButton* m_startBridge=nullptr;
    QComboBox* m_mode=nullptr;
    QComboBox* m_reportMode=nullptr;
    QPushButton* m_stepCheck=nullptr;
    QPushButton* m_stepImport=nullptr;
    QPushButton* m_stepFormats=nullptr;
    QPushButton* m_stepListing=nullptr;
    QPushButton* m_stepValidate=nullptr;
    QPushButton* m_runAll=nullptr;
    QPushButton* m_stepSubmit=nullptr;
    QComboBox* m_publication=nullptr;
    QCheckBox* m_includeListing=nullptr;
    QCheckBox* m_replaceTags=nullptr;
    QTableWidget* m_formats=nullptr;
    QTableWidget* m_upload=nullptr;
    QLabel* m_uploadListing=nullptr;
    QProgressBar* m_uploadProgress=nullptr;
    QJsonObject m_uploadState;     // <pack>/Marketplace/FabUpload.json
    QPushButton* m_cancel=nullptr;
    QProgressBar* m_progress=nullptr;
    QLabel* m_current=nullptr;
    QPlainTextEdit* m_log=nullptr;
};
}
