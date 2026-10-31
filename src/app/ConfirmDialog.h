#pragma once
#include "DialogChrome.h"
#include "Localization.h"
#include "UiDesign.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace UI {
// Application-styled confirmation (title bar, theme, danger button) instead of a native
// QMessageBox. The confirming button is the default and focused one (Enter / Space confirm at once);
// keyboard focus is shown as a highlighted button, never a dotted frame. Returns true on confirmation.
inline bool confirmAction(QWidget* parent, const QString& title, const QString& message,
                          const QString& confirmText, const QString& cancelText = I18n::text("Cancel")) {
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setMinimumWidth(440);
    auto* root = new QVBoxLayout(&dialog);
    root->setContentsMargins(0, 0, 0, 0);
    auto* body = new QWidget(&dialog);
    auto* content = new QVBoxLayout(body);
    content->setContentsMargins(18, 16, 18, 16);
    content->setSpacing(14);
    auto* text = new QLabel(message, body);
    text->setTextFormat(Qt::PlainText);
    text->setWordWrap(true);
    content->addWidget(text);
    auto* buttons = new QDialogButtonBox(body);
    auto* confirm = buttons->addButton(confirmText, QDialogButtonBox::AcceptRole);
    auto* cancel = buttons->addButton(cancelText, QDialogButtonBox::RejectRole);
    Design::role(confirm, "danger");
    cancel->setAutoDefault(false);
    confirm->setDefault(true);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    content->addWidget(buttons);
    root->addWidget(body);
    installDialogChrome(&dialog, root);
    Design::applyDialog(&dialog);
    // applyDialog styles "Cancel" as danger (red); here it is the safe choice: light blue hover.
    Design::role(cancel, "");
    cancel->setStyleSheet(Design::buttons() + "QPushButton:hover {background:#0284c7;color:white;}");
    // Icons: the destructive action carries the cross, the safe choice the arrow.
    confirm->setIcon(VectorIcons::get(IconType::WinClose, 19, "#b8d2f0", "#ffffff", "#e3f4ff"));
    cancel->setIcon(VectorIcons::get(IconType::ChevronRight, 19, "#b8d2f0", "#ffffff", "#e3f4ff"));
    // polishActions() grows the buttons after layout, and a word-wrapped label makes the height
    // depend on the width: size the window from its final width.
    const auto fitHeight = [&dialog, root] {
        dialog.adjustSize();
        const int height = std::max(dialog.height(), root->totalHeightForWidth(dialog.width()));
        dialog.setMinimumHeight(height);
        dialog.resize(dialog.width(), height);
    };
    fitHeight();
    QTimer::singleShot(0, &dialog, fitHeight);
    confirm->setFocus(Qt::TabFocusReason);  // shown highlighted: Enter / Space confirm
    return dialog.exec() == QDialog::Accepted;
}
}
