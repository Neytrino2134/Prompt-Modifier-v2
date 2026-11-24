#pragma once
#include <QString>

// Explorer verb "Вставить как файл": saves the current clipboard into a folder as a ready file.
//   image (PNG / CF_DIBV5 / CF_DIB) -> .png with alpha kept
//   a single link                   -> .url
//   text                            -> .txt (UTF-8)
//   HTML without text               -> .html
//   files (CF_HDROP)                -> nothing, that is the regular "Paste"
//   empty clipboard                 -> short notice
// New files never overwrite: "Clipboard 2026-11-24 14-32-05 (2).png". The saved file is
// selected in Explorer with its name in edit mode. Needs a running QApplication;
// returns the process exit code once done.
namespace ClipboardHubTool {
int pasteClipboardAsFile(const QString& folder);
}
