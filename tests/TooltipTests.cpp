#include "app/Application.h"
#include "app/StyledTooltip.h"
#include <QApplication>
#include <QEnterEvent>
#include <QPushButton>
#include <QScreen>
#include <QTimer>
#include <QEventLoop>
#include <iostream>
#include <stdexcept>

// Keep UI positioning checks independent of the application's window and settings.
QFont App::Application::getMainFont(float size, QFont::Weight weight, bool italic) {
    QFont font;
    font.setPointSizeF(size > 0 ? size : 10);
    font.setWeight(weight);
    font.setItalic(italic);
    return font;
}

static void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    try {
        QWidget panel;
        panel.setGeometry(400, 240, 220, 120);
        QWidget nested(&panel);
        nested.setGeometry(20, 20, 160, 70);
        QPushButton button("Tool", &nested);
        button.setGeometry(35, 20, 70, 25);
        button.setToolTip("Tool [Z]");
        panel.show();
        UI::StyledTooltip::installGlobalFilter();
        auto* tip = UI::StyledTooltip::instance();
        const auto hover = [&] {
            QEnterEvent enter(QPointF(5, 5), QPointF(5, 5), button.mapToGlobal(QPoint(5, 5)));
            QApplication::sendEvent(&button, &enter);
            check(tip->isVisible(), "Hover starts showing tooltip synchronously");
            QEventLoop loop;QTimer::singleShot(110,&loop,&QEventLoop::quit);loop.exec();
            check(tip->windowOpacity()>0.9,"Tooltip completes short fade in");
        };
        panel.setProperty("tooltipPlacement", "Top");
        hover();
        check(tip->geometry().bottom() < button.mapToGlobal(QPoint()).y(),
              "Nested horizontal-panel button tooltip must be above the button");
        panel.setProperty("tooltipPlacement", "Right");
        hover();
        check(tip->geometry().left() > button.mapToGlobal(QPoint(button.width(), 0)).x(),
              "Vertical-panel tooltip must move to the right without changing its text");
        panel.setProperty("tooltipPlacement", "Bottom");
        hover();
        check(tip->geometry().top() > button.mapToGlobal(QPoint(0, button.height())).y(),
              "Header/tab tooltip must be below the button");
        UI::StyledTooltip::showTooltip("Output Port", {300, 400}, UI::TooltipPlacement::Top);
        check(tip->isVisible() && tip->windowOpacity() > 0.9, "Canvas tooltip must appear immediately");
        const QPoint first = tip->pos();
        UI::StyledTooltip::showTooltip("Output Port", {350, 400}, UI::TooltipPlacement::Top);
        check(tip->pos() == first + QPoint(50, 0), "Identical port text must follow the new port anchor");
        const auto screen = QGuiApplication::primaryScreen()->availableGeometry();
        const QPoint edge(screen.left() + 5, screen.center().y());
        UI::StyledTooltip::showTooltip("Tool", edge, UI::TooltipPlacement::Left);
        check(tip->geometry().left() > edge.x(), "Screen edge fallback must avoid covering the control");
        UI::StyledTooltip::removeGlobalFilter();
        UI::StyledTooltip::hideTooltip();
        std::cout << "PASS: immediate hover, nested placement, orientation change and port anchors\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
