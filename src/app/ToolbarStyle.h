#pragma once
#include <QSettings>
#include <functional>

namespace UI::ToolbarStyle {
// "Modern" = edge-docked panels (no rounding on the window-side corners, auto-hide, pin button);
// "Classic" = the original floating rounded panels.
inline bool modern = true;
inline bool autoHide = true;
// Set by the main window: re-lays the panels out after the settings changed.
inline std::function<void()> onChanged;
inline void load() {
    QSettings s("PromptModifier2", "PromptModifierApp");
    modern = s.value("interface/toolbar_style", "modern").toString() == "modern";
    autoHide = s.value("interface/toolbar_autohide", true).toBool();
}
} // namespace UI::ToolbarStyle
