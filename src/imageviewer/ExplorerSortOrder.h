#pragma once
#include "FolderImageList.h"
#include <optional>

namespace ImageViewerApp {
// Sort column of an open Explorer window showing `folder` (IShellWindows -> IFolderView2::GetSortColumns).
// Prefers the foreground window when several show the folder; empty when none does or the column has no equivalent.
std::optional<SortOrder> explorerSortOrder(const QString& folder);
}
