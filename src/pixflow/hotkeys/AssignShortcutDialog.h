#pragma once

#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QKeySequence>
#include <QString>

namespace QuickCanvas {

class AssignShortcutDialog : public QDialog {
    Q_OBJECT

public:
    explicit AssignShortcutDialog(const QString& commandId, QWidget* parent = nullptr);
    ~AssignShortcutDialog() override = default;

    QKeySequence getSelectedShortcut() const { return m_selectedShortcut; }

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;

private:
    void setupUI();
    void updateShortcutDisplay();

    QString m_commandId;
    QString m_commandName;
    QKeySequence m_defaultShortcut;
    QKeySequence m_selectedShortcut;

    QLabel* m_titleLabel{nullptr};
    QLabel* m_keyDisplayLabel{nullptr};
    QLabel* m_conflictLabel{nullptr};
    QLabel* m_hintLabel{nullptr};

    QPushButton* m_btnApply{nullptr};
    QPushButton* m_btnClear{nullptr};
    QPushButton* m_btnReset{nullptr};
    QPushButton* m_btnCancel{nullptr};
};

} // namespace QuickCanvas
