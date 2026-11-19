#pragma once
#include <QWidget>

namespace MeshFlow {class ToolRegistry;}

namespace MeshFlow::Ui {
// Pipeline chain Prompt Modifier -> 3D Generation -> Blender -> Unreal -> Package
// Builder -> Marketplace with each stage's real status, plus the tool registry.
class DashboardPage final : public QWidget {
    Q_OBJECT
public:
    DashboardPage(const ToolRegistry& registry,QWidget* parent=nullptr);
signals:
    void pageRequested(const QString& pageId);
};
}
