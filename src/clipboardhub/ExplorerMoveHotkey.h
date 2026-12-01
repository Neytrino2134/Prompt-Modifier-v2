#pragma once
#include <functional>

class QObject;
class QString;
namespace ClipboardHubTool {
void installExplorerMoveHotkey(QObject* owner, std::function<void(const QString&)> move);
}
