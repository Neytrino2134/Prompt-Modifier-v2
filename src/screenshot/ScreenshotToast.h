#pragma once
#include <QString>

namespace ScreenshotTool {
// Small always-on-top notification above the tray area with an "Open folder" button.
// Qt tray balloons cannot carry buttons, so saved screenshots are announced with this card.
void showSavedToast(const QString& message, const QString& filePath);
}
