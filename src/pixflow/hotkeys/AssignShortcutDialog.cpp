#include "AssignShortcutDialog.h"
#include "HotkeyManager.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QApplication>

namespace QuickCanvas {

AssignShortcutDialog::AssignShortcutDialog(const QString& commandId, QWidget* parent)
    : QDialog(parent), m_commandId(commandId) {
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_DeleteOnClose, false);
    setAttribute(Qt::WA_TranslucentBackground, false);
    setFixedSize(380, 240);

    const auto* cmd = HotkeyManager::instance(this).getCommand(commandId);
    if (cmd) {
        m_commandName = cmd->name;
        m_defaultShortcut = cmd->defaultShortcut;
        m_selectedShortcut = cmd->currentShortcut;
    }

    setupUI();
    updateShortcutDisplay();
}

void AssignShortcutDialog::setupUI() {
    setStyleSheet(
        "QDialog {"
        "  background-color: #121824;"
        "  border: 1px solid #38BDF8;"
        "  border-radius: 8px;"
        "  font-family: 'Segoe UI', sans-serif;"
        "}"
        "QLabel {"
        "  color: #E2E8F0;"
        "  background: transparent;"
        "}"
        "QPushButton {"
        "  background-color: #1E293B;"
        "  border: 1px solid #334155;"
        "  border-radius: 6px;"
        "  padding: 6px 14px;"
        "  color: #CBD5E1;"
        "  font-size: 11px;"
        "  font-weight: 500;"
        "}"
        "QPushButton:hover {"
        "  background-color: #2D3E5F;"
        "  color: #FFFFFF;"
        "  border-color: #38BDF8;"
        "}"
    );

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(18, 16, 18, 16);
    mainLayout->setSpacing(12);

    m_titleLabel = new QLabel(QString("Назначить горячую клавишу\n<b>%1</b>").arg(m_commandName), this);
    m_titleLabel->setStyleSheet("font-size: 13px; color: #38BDF8;");
    m_titleLabel->setAlignment(Qt::AlignCenter);
    mainLayout->addWidget(m_titleLabel);

    // Box to display the recorded key
    m_keyDisplayLabel = new QLabel(this);
    m_keyDisplayLabel->setFixedHeight(52);
    m_keyDisplayLabel->setAlignment(Qt::AlignCenter);
    m_keyDisplayLabel->setStyleSheet(
        "QLabel {"
        "  background-color: #0B0F17;"
        "  border: 2px dashed #38BDF8;"
        "  border-radius: 8px;"
        "  font-size: 16px;"
        "  font-weight: bold;"
        "  color: #FFFFFF;"
        "  padding: 4px 10px;"
        "}"
    );
    mainLayout->addWidget(m_keyDisplayLabel);

    m_hintLabel = new QLabel("Нажмите комбинацию клавиш на клавиатуре\n(Backspace: удалить, Esc: отмена)", this);
    m_hintLabel->setStyleSheet("font-size: 10px; color: #94A3B8;");
    m_hintLabel->setAlignment(Qt::AlignCenter);
    mainLayout->addWidget(m_hintLabel);

    m_conflictLabel = new QLabel(this);
    m_conflictLabel->setStyleSheet("font-size: 10px; color: #F87171; font-weight: 500;");
    m_conflictLabel->setAlignment(Qt::AlignCenter);
    m_conflictLabel->setWordWrap(true);
    m_conflictLabel->hide();
    mainLayout->addWidget(m_conflictLabel);

    mainLayout->addStretch();

    // Buttons
    auto* btnLayout = new QHBoxLayout();
    btnLayout->setSpacing(8);

    m_btnClear = new QPushButton("Очистить", this);
    connect(m_btnClear, &QPushButton::clicked, this, [this]() {
        m_selectedShortcut = QKeySequence();
        updateShortcutDisplay();
    });

    m_btnReset = new QPushButton("По умолч.", this);
    connect(m_btnReset, &QPushButton::clicked, this, [this]() {
        m_selectedShortcut = m_defaultShortcut;
        updateShortcutDisplay();
    });

    m_btnCancel = new QPushButton("Отмена", this);
    connect(m_btnCancel, &QPushButton::clicked, this, &QDialog::reject);

    m_btnApply = new QPushButton("Применить", this);
    m_btnApply->setStyleSheet(
        "QPushButton {"
        "  background-color: #0284C7;"
        "  border: 1px solid #38BDF8;"
        "  color: #FFFFFF;"
        "  font-weight: bold;"
        "}"
        "QPushButton:hover { background-color: #0369A1; }"
    );
    connect(m_btnApply, &QPushButton::clicked, this, [this]() {
        HotkeyManager::instance(this).setShortcut(m_commandId, m_selectedShortcut);
        accept();
    });

    btnLayout->addWidget(m_btnClear);
    btnLayout->addWidget(m_btnReset);
    btnLayout->addStretch();
    btnLayout->addWidget(m_btnCancel);
    btnLayout->addWidget(m_btnApply);

    mainLayout->addLayout(btnLayout);
}

void AssignShortcutDialog::updateShortcutDisplay() {
    if (m_selectedShortcut.isEmpty()) {
        m_keyDisplayLabel->setText("< Нет клавиши >");
        m_keyDisplayLabel->setStyleSheet(
            "QLabel {"
            "  background-color: #0B0F17;"
            "  border: 2px dashed #475569;"
            "  border-radius: 8px;"
            "  font-size: 14px;"
            "  color: #64748B;"
            "}"
        );
        m_conflictLabel->hide();
    } else {
        m_keyDisplayLabel->setText(m_selectedShortcut.toString(QKeySequence::NativeText));
        m_keyDisplayLabel->setStyleSheet(
            "QLabel {"
            "  background-color: #0B0F17;"
            "  border: 2px solid #38BDF8;"
            "  border-radius: 8px;"
            "  font-size: 16px;"
            "  font-weight: bold;"
            "  color: #38BDF8;"
            "}"
        );

        // Check conflicts
        QStringList conflicts = HotkeyManager::instance(this).findConflicts(m_selectedShortcut, m_commandId);
        if (!conflicts.isEmpty()) {
            m_conflictLabel->setText(QString("⚠️ Уже используется: %1").arg(conflicts.join(", ")));
            m_conflictLabel->show();
        } else {
            m_conflictLabel->hide();
        }
    }
}

void AssignShortcutDialog::keyPressEvent(QKeyEvent* event) {
    int key = event->key();

    if (key == Qt::Key_Escape) {
        reject();
        return;
    }

    if (key == Qt::Key_Backspace || key == Qt::Key_Delete) {
        m_selectedShortcut = QKeySequence();
        updateShortcutDisplay();
        return;
    }

    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        m_btnApply->click();
        return;
    }

    // Ignore standalone modifier key presses
    if (key == Qt::Key_Control || key == Qt::Key_Shift ||
        key == Qt::Key_Alt || key == Qt::Key_Meta ||
        key == Qt::Key_AltGr || key == Qt::Key_unknown) {
        return;
    }

    // Combine modifiers + key
    Qt::KeyboardModifiers mods = event->modifiers();
    int keyWithModifiers = key;
    if (mods & Qt::ShiftModifier) keyWithModifiers |= Qt::ShiftModifier;
    if (mods & Qt::ControlModifier) keyWithModifiers |= Qt::ControlModifier;
    if (mods & Qt::AltModifier) keyWithModifiers |= Qt::AltModifier;
    if (mods & Qt::MetaModifier) keyWithModifiers |= Qt::MetaModifier;

    m_selectedShortcut = QKeySequence(keyWithModifiers);
    updateShortcutDisplay();
    event->accept();
}

void AssignShortcutDialog::keyReleaseEvent(QKeyEvent* event) {
    Q_UNUSED(event);
}

} // namespace QuickCanvas
