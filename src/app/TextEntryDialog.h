#pragma once
#include "DialogChrome.h"
#include <QDialogButtonBox>
#include <QLineEdit>

namespace UI {
class TextEntryDialog final : public QDialog {
public:
    TextEntryDialog(const QString& title,const QString& prompt,const QString& value,QWidget* parent=nullptr)
        : QDialog(parent) {
        setWindowTitle(title);
        setMinimumWidth(420);
        auto* root=new QVBoxLayout(this);root->setContentsMargins(0,0,0,0);root->setSpacing(0);
        auto* body=new QWidget(this);auto* content=new QVBoxLayout(body);
        content->setContentsMargins(18,16,18,12);content->setSpacing(12);
        content->addWidget(new QLabel(prompt,body));
        m_input=new QLineEdit(value,body);m_input->setObjectName("dialogTextInput");content->addWidget(m_input);
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel,body);
        buttons->button(QDialogButtonBox::Save)->setText("Сохранить");
        buttons->button(QDialogButtonBox::Cancel)->setText("Отмена");
        Design::role(buttons->button(QDialogButtonBox::Save),"primary");
        content->addWidget(buttons);root->addWidget(body,1);
        connect(buttons,&QDialogButtonBox::accepted,this,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
        connect(m_input,&QLineEdit::textChanged,this,[buttons](const QString& text){buttons->button(QDialogButtonBox::Save)->setEnabled(!text.trimmed().isEmpty());});
        buttons->button(QDialogButtonBox::Save)->setEnabled(!value.trimmed().isEmpty());
        installDialogChrome(this,root);Design::applyDialog(this);
        buttons->button(QDialogButtonBox::Save)->setDefault(true);
        m_input->selectAll();m_input->setFocus();
    }
    QString text() const {return m_input->text().trimmed();}
private:
    QLineEdit* m_input;
};
}
