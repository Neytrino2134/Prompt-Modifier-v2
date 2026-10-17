#pragma once
#include "PromptLibraryPanel.h"
#include <QTreeWidget>
#include <functional>
namespace UI {
// Compatibility entry point; all library management uses the shared panel.
class PromptLibraryDialog:public PromptLibraryPanel {
public:
    PromptLibraryDialog(QString currentPrompt,std::function<void(QString)> insert,QWidget* parent=nullptr);
};
}
