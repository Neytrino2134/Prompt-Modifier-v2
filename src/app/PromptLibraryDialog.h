#pragma once
#include <QDialog>
#include <QTreeWidget>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <functional>
#include "../services/PromptLibrary.h"
namespace UI {
class PromptLibraryDialog:public QDialog {
public:
    PromptLibraryDialog(QString currentPrompt,std::function<void(QString)> insert,QWidget* parent=nullptr);
private:
    void reload();void select();void save();void use();void importFile();void exportFile();
    QString parentFolder() const;
    Services::PromptLibrary& m_library;
    std::function<void(QString)> m_insert;
    QString m_currentPrompt;
    QTreeWidget* m_tree{};QLineEdit* m_name{};QPlainTextEdit* m_text{};
};
}
