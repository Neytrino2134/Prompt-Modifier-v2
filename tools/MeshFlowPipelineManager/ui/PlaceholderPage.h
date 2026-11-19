#pragma once
#include "core/PipelineCatalog.h"
#include <QWidget>

namespace MeshFlow {class ToolRegistry;}

namespace MeshFlow::Ui {
// Page of a module that is not connected yet: what it will do and which tools are
// reserved for it. It runs nothing and simulates nothing.
class PlaceholderPage final : public QWidget {
    Q_OBJECT
public:
    PlaceholderPage(const ModuleInfo& module,const ToolRegistry& registry,QWidget* parent=nullptr,QWidget* extra=nullptr);
};
}
