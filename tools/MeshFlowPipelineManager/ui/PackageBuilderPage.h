#pragma once
#include "core/ToolTypes.h"
#include "modules/PackageBuilder/PackageTypes.h"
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
class QSplitter;
class QTableWidget;

namespace MeshFlow {class ToolDispatcher;class ToolCall;}

namespace MeshFlow::Ui {
// Package Builder page. All work goes through the tool dispatcher
// (package.scan_project / package.build_archives), the same path a future AI uses.
class PackageBuilderPage final : public QWidget {
    Q_OBJECT
public:
    explicit PackageBuilderPage(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    void saveSettings() const;
    bool isBusy() const {return !m_call.isNull();}
    void cancelRunning();
    // Follows the pipeline Source folder from the window header (scans it when it changed).
    void setSourceRoot(const QString& root);
signals:
    void grantedFoldersChanged();
    // The project root the user chose here (Browse or typed); Media Gallery follows it.
    void projectRootChanged(const QString& root);
private:
    enum Column {ColInclude,ColType,ColSource,ColFiles,ColSize,ColStatus,ColCopy};
    void copyArchive(const QString& category);          // this format only, replacing its archive in Output
    void buildPackages(const QStringList& only);
    QWidget* buildSourceBox();
    QWidget* buildPackagesBox();
    QWidget* buildSettingsBox();
    QWidget* buildActionsRow();
    QWidget* buildProgressBox();
    void loadSettings();
    void browseRoot();
    void browseOutput();
    void setProjectRoot(const QString& root,bool scan);
    void applyPreset(const QString& id);
    void markCustom();
    void updateFullName();
    void scan();
    void build();
    void openOutput();
    void reassignSource(const QString& category);
    void resetSource(const QString& category);
    void fillTable(const Package::ScanResult& result);
    void updateRowStatuses(const QJsonObject& buildData);
    void setBusy(bool busy,const QString& what={});
    void appendLog(LogLevel level,const QString& message);
    void resetProgress();
    QJsonObject settingsArguments() const;
    QString outputDirectory() const;
    QStringList presetCategories() const;
    void grantFolders();

    ToolDispatcher& m_dispatcher;
    QPointer<ToolCall> m_call;
    Package::ScanResult m_scan;
    QMap<QString,QString> m_overrides;
    bool m_applyingPreset=false;
    int m_errors=0,m_warnings=0;

    QSplitter* m_mainSplitter=nullptr;
    QSplitter* m_topSplitter=nullptr;
    QLineEdit* m_root=nullptr;
    QComboBox* m_preset=nullptr;
    QTableWidget* m_table=nullptr;
    QLabel* m_scanSummary=nullptr;
    QLineEdit* m_namePrefix=nullptr;
    QLineEdit* m_packageIndex=nullptr;
    QLineEdit* m_packageName=nullptr;
    QLabel* m_fullName=nullptr;
    QLineEdit* m_output=nullptr;
    QLineEdit* m_template=nullptr;
    QComboBox* m_compression=nullptr;
    QCheckBox* m_preserve=nullptr;
    QCheckBox* m_overwrite=nullptr;
    QCheckBox* m_excludeTemp=nullptr;
    QCheckBox* m_clearMeshTemp=nullptr;
    QPlainTextEdit* m_exclusions=nullptr;
    QPushButton* m_browse=nullptr;
    QPushButton* m_scanButton=nullptr;
    QPushButton* m_scanAction=nullptr;
    QPushButton* m_buildButton=nullptr;
    QPushButton* m_cancelButton=nullptr;
    QPushButton* m_openOutput=nullptr;
    QProgressBar* m_progress=nullptr;
    QLabel* m_current=nullptr;
    QLabel* m_files=nullptr;
    QLabel* m_errorChip=nullptr;
    QLabel* m_warningChip=nullptr;
    QLabel* m_stateChip=nullptr;
    QPlainTextEdit* m_log=nullptr;
};
}
