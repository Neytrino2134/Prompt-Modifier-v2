#pragma once
#include "VectorIcons.h"
#include "../canvas/NodeEntity.h"
#include <QString>
#include <vector>

namespace UI {

enum class DockGroupType;

// The node groups of the bottom node dock, in dock order. The dock buttons and the Tab pie menu
// are both built from this list, so a node added here shows up in both.
struct DockNodeEntry {
    IconType icon;
    const char* title;
    Canvas::NodeKind kind;
    const char* description;
    const char* shortcut;
    // Same text as the dock button's tooltip: "Title (Shortcut)\nDescription".
    QString tooltip() const {
        QString tip = QString::fromUtf8(title);
        if (shortcut && *shortcut) tip += " (" + QString::fromUtf8(shortcut) + ")";
        const QString desc = QString::fromUtf8(description);
        if (!desc.isEmpty() && desc != QString::fromUtf8(title)) tip += "\n" + desc;
        return tip;
    }
};

struct DockNodeGroup {
    DockGroupType type;
    const char* title;
    IconType icon;
    std::vector<DockNodeEntry> nodes;
};

const std::vector<DockNodeGroup>& dockNodeGroups();

} // namespace UI
