// Drives the icon editor with mouse events: fill, rectangular selection, magic wand and selection clipping.
// Usage: IconEditorToolsTests [screenshot.png]
// The editor is intentionally never destroyed, so the user's remembered editor settings stay untouched.
#include "app/IconPixelEditor.h"
#include <QApplication>
#include <QCheckBox>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QToolButton>
#include <cmath>
#include <cstdio>
#include <cstdlib>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    constexpr int Size = 16;
    const QColor red(255, 0, 0), blue(0, 0, 255), green(0, 255, 0), yellow(255, 255, 0);
    QImage initial(Size, Size, QImage::Format_ARGB32);
    initial.fill(red);
    {
        QPainter p(&initial);
        p.fillRect(8, 0, 8, 16, blue);
    }
    auto* editor = new UI::IconPixelEditor(Size, initial, nullptr);
    editor->setWindowState(Qt::WindowNoState);
    editor->resize(1100, 860);
    editor->show();
    app.processEvents();

    QWidget* canvas = nullptr;
    for (auto* w : editor->findChildren<QWidget*>())
        if (w->minimumWidth() == 320 && w->minimumHeight() == 320) canvas = w;
    check(canvas != nullptr, "canvas found");
    if (!canvas) std::_Exit(1);

    const auto tool = [&](const char* id) {
        for (auto* b : editor->findChildren<QToolButton*>())
            if (b->property("shortcutCommand").toString() == id) { b->click(); app.processEvents(); return; }
        check(false, id);
    };
    const auto button = [&](const char* text) {
        for (auto* b : editor->findChildren<QPushButton*>())
            if (b->text() == text) { b->click(); app.processEvents(); return; }
        check(false, text);
    };
    const auto setColor = [&](const QColor& color) {
        for (auto* s : editor->findChildren<QSlider*>())
            if (s->maximum() == 255 && s->toolTip().isEmpty()) s->setValue(255);
        auto* hex = editor->findChild<QLineEdit*>();
        hex->setText(color.name());
        QMetaObject::invokeMethod(hex, "editingFinished");
    };
    for (auto* s : editor->findChildren<QSlider*>())
        if (s->maximum() == 255 && !s->toolTip().isEmpty()) s->setValue(10);
    QCheckBox* contiguous = nullptr;
    for (auto* box : editor->findChildren<QCheckBox*>())
        if (box->text() == "Contiguous") contiguous = box;
    check(contiguous != nullptr, "contiguous option present");
    if (contiguous) contiguous->setChecked(true);
    app.processEvents();

    const auto at = [&](int x, int y) {
        const double zoom = std::max(1.0, std::floor(std::min(canvas->width() - 32, canvas->height() - 32) / double(Size)));
        return QPointF((canvas->width() - Size * zoom) / 2 + (x + 0.5) * zoom, (canvas->height() - Size * zoom) / 2 + (y + 0.5) * zoom);
    };
    tool("UI::IconPixelEditor.fit");
    const auto send = [&](QEvent::Type type, QPointF pos, Qt::MouseButton b, Qt::MouseButtons held, Qt::KeyboardModifiers mods) {
        QMouseEvent event(type, pos, canvas->mapToGlobal(pos), b, held, mods);
        QApplication::sendEvent(canvas, &event);
    };
    const auto drag = [&](QPoint from, QPoint to, Qt::KeyboardModifiers mods = Qt::NoModifier) {
        send(QEvent::MouseButtonPress, at(from.x(), from.y()), Qt::LeftButton, Qt::LeftButton, mods);
        if (to != from) send(QEvent::MouseMove, at(to.x(), to.y()), Qt::NoButton, Qt::LeftButton, mods);
        send(QEvent::MouseButtonRelease, at(to.x(), to.y()), Qt::LeftButton, Qt::NoButton, mods);
        app.processEvents();
    };
    const auto click = [&](int x, int y, Qt::KeyboardModifiers mods = Qt::NoModifier) { drag({x, y}, {x, y}, mods); };
    const auto pixel = [&](int x, int y) { return editor->result().pixelColor(x, y); };

    tool("UI::IconPixelEditor.fill");
    setColor(green);
    click(2, 2);
    check(pixel(0, 0) == green && pixel(7, 15) == green && pixel(8, 0) == blue, "fill paints only the connected area");

    tool("UI::IconPixelEditor.select");
    drag({2, 2}, {5, 5});
    setColor(yellow);
    button("Fill selection");
    check(pixel(2, 2) == yellow && pixel(5, 5) == yellow && pixel(6, 5) == green && pixel(1, 2) == green, "rectangle selection is filled exactly");

    tool("UI::IconPixelEditor.pencil");
    setColor(red);
    click(10, 10);
    check(pixel(10, 10) == blue, "pencil does not paint outside the selection");
    click(3, 3);
    check(pixel(3, 3) == red, "pencil paints inside the selection");

    tool("UI::IconPixelEditor.wand");
    click(12, 8);
    if (argc > 1) editor->grab().save(QString::fromLocal8Bit(argv[1]));
    button("Clear pixels");
    check(pixel(12, 8).alpha() == 0 && pixel(8, 0).alpha() == 0 && pixel(7, 0) == green, "magic wand selects the blue area only");

    // Add / subtract: select everything, remove the left half with Ctrl, clear the rest.
    tool("UI::IconPixelEditor.select");
    drag({0, 0}, {15, 15});
    drag({0, 0}, {7, 15}, Qt::ControlModifier);
    setColor(blue);
    button("Fill selection");
    check(pixel(8, 8) == blue && pixel(15, 15) == blue && pixel(7, 8) == green, "Ctrl subtracts from the selection");
    drag({0, 0}, {0, 3}, Qt::ShiftModifier);
    setColor(red);
    button("Fill selection");
    check(pixel(0, 0) == red && pixel(0, 3) == red && pixel(0, 4) == green && pixel(9, 9) == red, "Shift adds to the selection");
    click(4, 4);
    tool("UI::IconPixelEditor.pencil");
    setColor(yellow);
    click(12, 12);
    check(pixel(12, 12) == yellow, "a click without a drag deselects");

    // Non-contiguous wand picks matching pixels anywhere.
    click(1, 14);
    if (contiguous) contiguous->setChecked(false);
    tool("UI::IconPixelEditor.wand");
    click(12, 12);
    setColor(blue);
    button("Fill selection");
    check(pixel(1, 14) == blue && pixel(12, 12) == blue, "non-contiguous wand selects every matching pixel");

    std::fflush(stdout);
    std::_Exit(failures ? 1 : 0);
}
