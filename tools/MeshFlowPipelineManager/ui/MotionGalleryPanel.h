#pragma once
#include "core/ToolDispatcher.h"
#include <QJsonObject>
#include <QPointer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;

namespace MeshFlow::Ui {
// The MeshFlow Motion tab of the Media Gallery page: renders the FAB gallery with MeshFlow Motion
// (motion.gallery_render), shows what motion.inspect_pack knows about the pack's gallery
// (fresh / stale / missing slides, warnings) and previews the images in <pack>\Output\MediaGallery\FAB.
// Every call runs through the ToolDispatcher in the background.
class MotionGalleryPanel final : public QWidget {
    Q_OBJECT
public:
    explicit MotionGalleryPanel(ToolDispatcher& dispatcher,QWidget* parent=nullptr);
    bool isBusy() const {return m_call!=nullptr;}
public slots:
    // The pack shared by both tabs; reloads the summary.
    void setPack(const QString& packRoot);
    void refresh();
signals:
    void settingsRequested();
protected:
    void showEvent(QShowEvent* event) override;
private:
    void refreshStatus();
    void showSummary(const QJsonObject& inspect,const QString& error);
    void reloadGrid(const QString& folder);
    void loadNextThumbnails();
    void render();
    void setBusy(bool busy);
    void appendLog(LogLevel level,const QString& message);
    QString design() const;

    ToolDispatcher& m_dispatcher;
    QPointer<ToolCall> m_call;      // motion.gallery_render
    QPointer<ToolCall> m_inspect;   // motion.inspect_pack
    QString m_pack;
    QString m_outDir;
    QString m_gridFolder;
    QJsonObject m_slideStatus;      // file name -> fresh | stale | missing
    bool m_available=false;
    int m_inspectGeneration=0;
    int m_thumbGeneration=0;
    QStringList m_thumbQueue;

    QLabel* m_status=nullptr;
    QPushButton* m_settings=nullptr;
    QComboBox* m_design=nullptr;
    QCheckBox* m_force=nullptr;
    QLabel* m_summary=nullptr;
    QLabel* m_gridInfo=nullptr;
    QPushButton* m_render=nullptr;
    QPushButton* m_cancel=nullptr;
    QPushButton* m_openMotion=nullptr;
    QPushButton* m_openFolder=nullptr;
    QProgressBar* m_progress=nullptr;
    QLabel* m_current=nullptr;
    QPlainTextEdit* m_log=nullptr;
    QListWidget* m_grid=nullptr;
};
}
