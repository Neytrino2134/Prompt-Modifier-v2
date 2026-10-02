#pragma once

#include <QDialog>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QPoint>
#include <QMouseEvent>

namespace UI {

class HelpModal : public QDialog {
    Q_OBJECT
public:
    explicit HelpModal(QWidget* parent = nullptr);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void setupUI();
    QWidget* createShortcutsTab();
    QWidget* createLinksTab();
    void addShortcutSection(QVBoxLayout* layout, const QString& title, const std::vector<std::pair<QString, QString>>& shortcuts);

    QPoint m_dragPos;
    bool m_isDragging{false};
};

} // namespace UI
