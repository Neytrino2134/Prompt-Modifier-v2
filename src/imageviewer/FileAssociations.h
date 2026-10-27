#pragma once
#include <QString>

namespace ImageViewerApp::FileAssociations {
inline constexpr auto ProgId=L"PromptModifier.ImageViewer.Image";
inline constexpr auto ApplicationName=L"PromptModifier Image Viewer";

// Per-user registration (HKCU\Software\Classes): no elevation required. Adds the
// viewer to Explorer's "Open with" list and to Settings > Default apps. Windows
// lets only the user pick the default handler, so openDefaultAppsSettings() takes them there.
bool registerViewer(const QString& executable,QString* error);
bool unregisterViewer(QString* error);
bool isRegistered(const QString& executable);
void openDefaultAppsSettings();
}
