#pragma once
#include <QString>
#include "../tools/ITool.h"
class QPushButton;
class QToolButton;
class QWidget;
namespace QuickCanvas {
QPushButton *makeSettingsIconButton(QWidget *parent);
QToolButton *makeEditorToolButton(ToolType type, const QString &tooltip, QWidget *parent);
} // namespace QuickCanvas
