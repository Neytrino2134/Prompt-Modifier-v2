#pragma once

#include <QMenu>
#include <QString>
#include <QPoint>
#include <QWidget>
#include <QAction>

namespace QuickCanvas {

class BlenderContextMenu : public QMenu {
    Q_OBJECT

public:
    explicit BlenderContextMenu(const QString& commandId, QWidget* parent = nullptr);
    ~BlenderContextMenu() override = default;

    static void showForCommand(const QString& commandId, const QPoint& globalPos, QWidget* parent = nullptr);
    static void attachToWidget(QWidget* widget, const QString& commandId);
    static void attachToMenu(QMenu* menu);

private:
    void populate(const QString& commandId);
};

} // namespace QuickCanvas
