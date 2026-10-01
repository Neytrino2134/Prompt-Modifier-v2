#pragma once

#include <QDialog>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QLabel>
#include <QPushButton>

namespace UI {

class HelpModal : public QDialog {
    Q_OBJECT
public:
    explicit HelpModal(QWidget* parent = nullptr);

private:
    void setupUI();
    QWidget* createShortcutsTab();
    QWidget* createLinksTab();
    void addShortcutSection(QVBoxLayout* layout, const QString& title, const std::vector<std::pair<QString, QString>>& shortcuts);
};

} // namespace UI
