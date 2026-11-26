#pragma once
#include <QWidget>

namespace MeshFlow::Ui {
// Application settings (QSettings "MeshFlow/MeshFlowPipelineManager").
class SettingsPage final : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPage(QWidget* parent=nullptr);
    static bool singleInstance();
    static qint64 largeArchiveBytes();
    // Agent control mode: agent calls run without confirmation dialogs (default on).
    static bool agentAutoApprove();
signals:
    void agentControlChanged(bool autoApprove);
    void testNotificationRequested();
    void resetLayoutRequested();
    void largeArchiveLimitChanged();
    void blenderSettingsChanged();
    void mediaGallerySettingsChanged();
    void marketplaceSettingsChanged();
};
}
