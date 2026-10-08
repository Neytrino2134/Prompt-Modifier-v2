#pragma once

#include <QDialog>
#include <QListWidget>
#include <memory>
#include "../storage/AutosaveManager.h"

namespace QuickCanvas {

class RecentCapturesDialog : public QDialog {
    Q_OBJECT

public:
    explicit RecentCapturesDialog(AutosaveManager* autosaveManager, QWidget* parent = nullptr);
    ~RecentCapturesDialog() override = default;

signals:
    void openProjectRequested(const QString& filePath);

private:
    void setupUI();
    void loadProjects();

    AutosaveManager* m_autosaveManager;
    QListWidget* m_listWidget;
};

} // namespace QuickCanvas
