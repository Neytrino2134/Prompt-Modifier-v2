#pragma once
#include "DialogChrome.h"
#include <QDialogButtonBox>
#include <QLineEdit>

namespace UI {
// Styled replacement for QInputDialog::getText: frameless dialog with the app title bar and dark blue chrome.
inline bool promptText(QWidget *parent, const QString &title, const QString &label, QString &text) {
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.setMinimumWidth(440);
    auto *root = new QVBoxLayout(&dialog);
    root->setContentsMargins(1, 1, 1, 1);
    root->setSpacing(0);
    auto *body = new QWidget(&dialog);
    auto *content = new QVBoxLayout(body);
    content->setContentsMargins(18, 16, 18, 14);
    content->setSpacing(10);
    auto *caption = new QLabel(label, body);
    caption->setStyleSheet("color:#b8d2f0;font-size:13px;background:transparent;");
    auto *edit = new QLineEdit(text, body);
    edit->setMinimumHeight(38);
    edit->setStyleSheet("QLineEdit { background:#101c2b; color:#e2ecfa; border:1px solid #28374d; border-radius:8px;"
                        " padding:0 10px; font-size:14px; selection-background-color:#007dbd; }"
                        "QLineEdit:focus { border-color:#38bdf8; }");
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, body);
    content->addWidget(caption);
    content->addWidget(edit);
    content->addSpacing(4);
    content->addWidget(buttons);
    root->addWidget(body, 1);
    installDialogChrome(&dialog, root);
    Design::applyDialog(&dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    edit->selectAll();
    edit->setFocus();
    if (dialog.exec() != QDialog::Accepted)
        return false;
    text = edit->text();
    return true;
}
} // namespace UI
