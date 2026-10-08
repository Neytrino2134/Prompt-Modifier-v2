# Native UI design system

`src/app/UiDesign.h` defines the shared Midnight/Cyan palette, button states,
semantic primary/danger roles, badges, form controls, lists, tables and tabs.
Main chrome uses 40 x 40 buttons with 24-unit vector glyphs. Window radius is
14 px; button radius is 8 px. Compact canvas view controls retain smaller hit
areas where a full-height rail must fit the existing controls.
The left canvas tool rail uses 28 x 28 buttons and 18 px glyphs. Dialog title
bars and outer frame surfaces share #0d1725; their thin outline is #304962.
The main window edge highlights in muted #536b84 without changing border width.

`DialogChrome.h` supplies a draggable 60 px title bar, vector window controls,
a rounded resize mask and an outline painted above content. Catalog retains
its existing outline ownership and safe tab-navigation area. Live preferences,
queue/history operations, library import/export and editor state remain in
individual dialogs.

`HeaderActionRow.h` forwards overflow menu actions to the original buttons.
Window controls remain on the first row; the status-row visibility switch is
also kept there so the hidden row can always be reopened. Canvas tabs scroll
inside their own viewport rather than widening the entire application.
Live tab rebuilds explicitly show new children and recompute scroll content
width, including after renaming. Smoke coverage adds/removes/renames tabs
after the header is already visible.

`VectorIcons.cpp` uses a common 24-unit SVG grid and caches normal, hover,
checked and disabled icon variants at 1x, 2x and 3x scale. Existing node icon
style/size/radius preferences remain independent.

Glass is still composed from the existing canvas backdrop. The redesign adds
no GPU readback, blur capture pipeline or per-frame SVG generation.
For native canvas surfaces, Qt restores the full captured GPU rectangle before
clipping child controls. The GPU image already contains rounded glass and the
unchanged canvas in the corners; clipping that image again exposes a black Qt
backing-store corner. Canvas view controls use the same 14 px radius in Qt and
the GPU overlay. Corner restoration reuses the existing capture atlas.

Notifications retain a separate alpha backing store to clear slide-animation
frames without trails. The layer is shown only while its canvas owner is visible,
active and not minimized; new/duplicate notifications cannot raise it over other
windows. Pending cards may reappear on activation until their normal expiry.
The stack geometry is clipped to the canvas, including small resized windows.

Validation: run the root `build.bat` (all 27 suites). Native workspace smoke
checks shared chrome, action routes and header widths of 940/1440 px. Set
`PM_UI_CAPTURE` to an output folder and run
`build-jump\PromptModifier2.exe --smoke-test` to capture real widget images
for the header, Help, Preferences, History, Queue, Catalog, Library and logs.
