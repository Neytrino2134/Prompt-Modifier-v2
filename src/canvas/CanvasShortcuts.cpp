#include "app/ShortcutRegistry.h"
#include "CanvasWidgetSupport.h"

namespace UI {

void CanvasWidget::registerShortcuts() {
    auto &registry = ShortcutRegistry::instance();
    registry.add("canvas.hide", "Холст", "Hide / Show Node Panels", {QKeySequence("H")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("H")[0].key(),
                        QKeySequence("H")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.delete", "Холст", "Delete Selected",
                 {QKeySequence("Delete"), QKeySequence("Backspace"), QKeySequence("X")}, this, [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("Delete")[0].key(),
                                     QKeySequence("Delete")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    registry.add("canvas.search", "Холст", "Quick Search / Add Node",
                 {QKeySequence("Tab"), QKeySequence("Ctrl+F")}, this, [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("Tab")[0].key(),
                                     QKeySequence("Tab")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    registry.add("canvas.hud", "Холст", "Performance HUD", {QKeySequence("F3")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("F3")[0].key(),
                        QKeySequence("F3")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.fullscreen", "Холст", "Fullscreen", {QKeySequence("Shift+F"), QKeySequence("F11")},
                 this, [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("Shift+F")[0].key(),
                                     QKeySequence("Shift+F")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    registry.add("canvas.undo", "Холст", "Undo", {QKeySequence("Ctrl+Z")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Ctrl+Z")[0].key(),
                        QKeySequence("Ctrl+Z")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.redo", "Холст", "Redo", {QKeySequence("Ctrl+Y"), QKeySequence("Ctrl+Shift+Z")}, this,
                 [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("Ctrl+Y")[0].key(),
                                     QKeySequence("Ctrl+Y")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    registry.add("canvas.cut", "Холст", "Cut Selection", {QKeySequence("Ctrl+X")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Ctrl+X")[0].key(),
                        QKeySequence("Ctrl+X")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.copy", "Холст", "Copy Selection", {QKeySequence("Ctrl+C")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Ctrl+C")[0].key(),
                        QKeySequence("Ctrl+C")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.duplicate", "Холст", "Duplicate with Content", {QKeySequence("Ctrl+D")}, this,
                 [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("Ctrl+D")[0].key(),
                                     QKeySequence("Ctrl+D")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    const auto bypass = [this](const char *keys) {
        return [this, keys] {
            const QKeySequence sequence(QString::fromLatin1(keys));
            setProperty("shortcutBypass", true);
            QKeyEvent event(QEvent::KeyPress, sequence[0].key(), sequence[0].keyboardModifiers());
            keyPressEvent(&event);
            setProperty("shortcutBypass", false);
        };
    };
    registry.add("canvas.duplicateNode", "Холст", "Duplicate Node", {QKeySequence("D")}, this, bypass("D"));
    registry.add("canvas.dockLeft", "Холст", "Dock Node to Left Half", {QKeySequence("Ctrl+Left")}, this,
                 bypass("Ctrl+Left"));
    registry.add("canvas.dockRight", "Холст", "Dock Node to Right Half", {QKeySequence("Ctrl+Right")}, this,
                 bypass("Ctrl+Right"));
    registry.add("canvas.detach", "Холст", "Detach Node into Window", {QKeySequence("Ctrl+Up")}, this,
                 bypass("Ctrl+Up"));
    registry.add("canvas.returnToCanvas", "Холст", "Return Node to Canvas", {QKeySequence("Ctrl+Down")}, this,
                 bypass("Ctrl+Down"));
    registry.add("canvas.paste", "Холст", "Paste", {QKeySequence("Ctrl+V")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Ctrl+V")[0].key(),
                        QKeySequence("Ctrl+V")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.pasteImage", "Холст", "Paste Image Without Node", {QKeySequence("Ctrl+Shift+V")}, this,
                 bypass("Ctrl+Shift+V"));
    registry.add("canvas.all", "Холст", "Select All", {QKeySequence("Ctrl+A")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Ctrl+A")[0].key(),
                        QKeySequence("Ctrl+A")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.benchmark", "Холст", "Benchmark 500 Nodes", {QKeySequence("Ctrl+B")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Ctrl+B")[0].key(),
                        QKeySequence("Ctrl+B")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.snap", "Холст", "Snap to Grid", {QKeySequence("Shift+W")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Shift+W")[0].key(),
                        QKeySequence("Shift+W")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.guides", "Холст", "Smart Guides", {QKeySequence("Shift+L")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Shift+L")[0].key(),
                        QKeySequence("Shift+L")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.wires", "Холст", "Orthogonal Wires", {QKeySequence("Shift+E")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Shift+E")[0].key(),
                        QKeySequence("Shift+E")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.frame", "Холст", "Frame Selection / All", {QKeySequence("F")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("F")[0].key(),
                        QKeySequence("F")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.edit", "Холст", "Edit Tool", {QKeySequence("V")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("V")[0].key(),
                        QKeySequence("V")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.cutter", "Холст", "Cutter Tool", {QKeySequence("C")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("C")[0].key(),
                        QKeySequence("C")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.marquee", "Холст", "Box Selection Tool", {QKeySequence("S")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("S")[0].key(),
                        QKeySequence("S")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.reroute", "Холст", "Reroute Tool", {QKeySequence("R")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("R")[0].key(),
                        QKeySequence("R")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.dolly", "Холст", "Dolly Zoom", {QKeySequence("Z")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Z")[0].key(),
                        QKeySequence("Z")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.text", "Холст", "Text Menu (Text Tool / Text Input Node)", {QKeySequence("T")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("T")[0].key(),
                        QKeySequence("T")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.viewer", "Холст", "Image Viewer Node", {QKeySequence("Shift+V"), QKeySequence("W")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("W")[0].key(),
                        QKeySequence("W")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.images", "Холст", "Image Input Node", {QKeySequence("I")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("I")[0].key(),
                        QKeySequence("I")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.processor", "Холст", "Prompt Processor Node", {QKeySequence("P")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("P")[0].key(),
                        QKeySequence("P")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.output", "Холст", "Image Output Node", {QKeySequence("O")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("O")[0].key(),
                        QKeySequence("O")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.deselect", "Холст", "Deselect All Nodes", {QKeySequence("Alt+A")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Alt+A")[0].key(),
                        QKeySequence("Alt+A")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.analyzer", "Холст", "Select All Nodes", {QKeySequence("A")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("A")[0].key(),
                        QKeySequence("A")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.media", "Холст", "Media Viewer Node", {QKeySequence("M")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("M")[0].key(),
                        QKeySequence("M")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.translator", "Холст", "Translator Node", {QKeySequence("L")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("L")[0].key(),
                        QKeySequence("L")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.note", "Холст", "Note Node", {QKeySequence("N")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("N")[0].key(),
                        QKeySequence("N")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.sequence", "Холст", "Prompt Sequence Editor", {QKeySequence("Ctrl+Alt+Q")}, this,
                 [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("Ctrl+Alt+Q")[0].key(),
                                     QKeySequence("Ctrl+Alt+Q")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    registry.add("canvas.video", "Холст", "Video Editor Node", {QKeySequence("E")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("E")[0].key(),
                        QKeySequence("E")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.chat", "Холст", "Gemini Chat Node", {QKeySequence("G")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("G")[0].key(),
                        QKeySequence("G")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.imageEditor", "Холст", "AI Image Editor", {QKeySequence("Shift+I")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Shift+I")[0].key(),
                        QKeySequence("Shift+I")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.imageAnalyzer", "Холст", "Image Analyzer", {QKeySequence("Shift+A")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Shift+A")[0].key(),
                        QKeySequence("Shift+A")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.character", "Холст", "Character Generator", {QKeySequence("Shift+C")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Shift+C")[0].key(),
                        QKeySequence("Shift+C")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.data", "Холст", "Data Reader", {QKeySequence("Shift+R")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Shift+R")[0].key(),
                        QKeySequence("Shift+R")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.storyboard", "Холст", "Prompt Sequence Editor / Storyboard",
                 {QKeySequence("Shift+Q")}, this, [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("Shift+Q")[0].key(),
                                     QKeySequence("Shift+Q")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    registry.add("canvas.threeD", "Холст", "3D Generator", {QKeySequence("Shift+T")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Shift+T")[0].key(),
                        QKeySequence("Shift+T")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.videoPrompt", "Холст", "Video Prompt Processor", {QKeySequence("Shift+P")}, this,
                 [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("Shift+P")[0].key(),
                                     QKeySequence("Shift+P")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    registry.add("canvas.videoOutput", "Холст", "Video Output", {QKeySequence("Shift+O")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("Shift+O")[0].key(),
                        QKeySequence("Shift+O")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.characterCard", "Холст", "Character Card", {QKeySequence("Ctrl+Shift+C")}, this,
                 [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("Ctrl+Shift+C")[0].key(),
                                     QKeySequence("Ctrl+Shift+C")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    registry.add("canvas.characterAnalyzer", "Холст", "Character Analyzer", {QKeySequence("Ctrl+Shift+A")},
                 this, [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("Ctrl+Shift+A")[0].key(),
                                     QKeySequence("Ctrl+Shift+A")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    registry.add("canvas.align.left", "Холст: выделение", "Align Left", {QKeySequence("F")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("F")[0].key(),
                        QKeySequence("F")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.align.horizontal", "Холст: выделение", "Align Center Horizontal",
                 {QKeySequence("E")}, this, [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("E")[0].key(),
                                     QKeySequence("E")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    registry.add("canvas.align.right", "Холст: выделение", "Align Right", {QKeySequence("R")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("R")[0].key(),
                        QKeySequence("R")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.align.top", "Холст: выделение", "Align Top", {QKeySequence("T")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("T")[0].key(),
                        QKeySequence("T")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.align.vertical", "Холст: выделение", "Align Center Vertical", {QKeySequence("D")},
                 this, [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("D")[0].key(),
                                     QKeySequence("D")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    registry.add("canvas.align.bottom", "Холст: выделение", "Align Bottom", {QKeySequence("B")}, this,
                 [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("B")[0].key(),
                                     QKeySequence("B")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    registry.add("canvas.align.group", "Холст: выделение", "Group Selected", {QKeySequence("G")}, this,
                 [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("G")[0].key(),
                                     QKeySequence("G")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    registry.add("canvas.align.distributeX", "Холст: выделение", "Distribute Horizontally",
                 {QKeySequence("Ctrl+D")}, this, [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("Ctrl+D")[0].key(),
                                     QKeySequence("Ctrl+D")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
    registry.add("canvas.align.optimize", "Холст: выделение", "Optimize Layout", {QKeySequence("P")}, this, [this] {
        setProperty("shortcutBypass", true);
        QKeyEvent event(QEvent::KeyPress, QKeySequence("P")[0].key(),
                        QKeySequence("P")[0].keyboardModifiers());
        keyPressEvent(&event);
        setProperty("shortcutBypass", false);
    });
    registry.add("canvas.align.distributeY", "Холст: выделение", "Distribute Vertically",
                 {QKeySequence("Ctrl+E")}, this, [this] {
                     setProperty("shortcutBypass", true);
                     QKeyEvent event(QEvent::KeyPress, QKeySequence("Ctrl+E")[0].key(),
                                     QKeySequence("Ctrl+E")[0].keyboardModifiers());
                     keyPressEvent(&event);
                     setProperty("shortcutBypass", false);
                 });
}

} // namespace UI
