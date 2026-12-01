#pragma once
#include <QString>

class QWidget;
namespace ClipboardHubTool {
QWidget* showDownloadSortNotice(const QString& message, const QString& file = {}, QWidget* previous = nullptr);
}
