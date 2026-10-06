#include "canvas/CanvasScene.h"
#include "canvas/CanvasSelectionActions.h"
#include "canvas/ImageEntity.h"
#include "commands/CommandHistory.h"
#include <QCoreApplication>
#include <array>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
bool near(float a, float b) { return std::abs(a - b) < 0.001f; }
void sameBounds(const Canvas::Rect& actual, const Canvas::Rect& expected) {
    check(near(actual.x, expected.x) && near(actual.y, expected.y) &&
          near(actual.width, expected.width) && near(actual.height, expected.height),
          "Entity geometry changed unexpectedly");
}

void testMode(Canvas::NodeAlignMode mode, const std::array<Canvas::Point2D, 3>& expected) {
    Canvas::CanvasScene scene;
    Commands::CommandHistory history;
    const std::array<Canvas::Rect, 3> original{{{-100, 40, 20, 10}, {10, -20, 50, 60}, {90, 90, 30, 20}}};
    for (size_t i = 0; i < original.size(); ++i) {
        scene.addEntity(std::make_shared<Canvas::ImageEntity>(i + 1, "", original[i]));
        scene.select(i + 1, false);
    }
    const Canvas::Rect untouched{400, 400, 10, 10};
    scene.addEntity(std::make_shared<Canvas::ImageEntity>(4, "", untouched));
    int statuses = 0, historyNotifications = 0;
    history.setOnHistoryChanged([&] { ++historyNotifications; });
    Canvas::alignSelectedEntities(scene, history, mode, [&](const QString& message) {
        ++statuses;
        check(!message.isEmpty(), "Alignment status disappeared");
        check(!history.canUndo(), "History notification preceded alignment status");
        for (size_t i = 0; i < original.size(); ++i) {
            const auto& b = scene.getEntity(i + 1)->getBounds();
            check(near(b.x, expected[i].x) && near(b.y, expected[i].y), "Status emitted before scene movement");
        }
    });
    check(statuses == 1 && historyNotifications == 1 && history.canUndo(), "Alignment is not one undo operation");
    for (size_t i = 0; i < original.size(); ++i) {
        const Canvas::Rect moved{expected[i].x, expected[i].y, original[i].width, original[i].height};
        sameBounds(scene.getEntity(i + 1)->getBounds(), moved);
        const auto visible = scene.queryInRect(moved);
        check(std::any_of(visible.begin(), visible.end(), [&](const auto& item) { return item->getId() == i + 1; }),
              "Spatial index lost the moved entity");
    }
    sameBounds(scene.getEntity(4)->getBounds(), untouched);
    check(scene.getSelectedCount() == 3, "Alignment changed selection");
    history.undo();
    for (size_t i = 0; i < original.size(); ++i) sameBounds(scene.getEntity(i + 1)->getBounds(), original[i]);
    check(!history.canUndo() && history.canRedo(), "Undo history boundary changed");
    history.redo();
    for (size_t i = 0; i < original.size(); ++i)
        sameBounds(scene.getEntity(i + 1)->getBounds(), {expected[i].x, expected[i].y, original[i].width, original[i].height});
    check(historyNotifications == 3, "Undo/redo notification count changed");
}

void testSmallSelection() {
    Canvas::CanvasScene scene;
    Commands::CommandHistory history;
    int statuses = 0;
    auto status = [&](const QString& message) {
        check(message == "Select at least 2 entities to align", "Small-selection status changed");
        ++statuses;
    };
    Canvas::alignSelectedEntities(scene, history, Canvas::NodeAlignMode::Left, status);
    scene.addEntity(std::make_shared<Canvas::ImageEntity>(1, "", Canvas::Rect{15, 20, 10, 10}));
    scene.select(1);
    Canvas::alignSelectedEntities(scene, history, Canvas::NodeAlignMode::Bottom, status);
    check(statuses == 2 && !history.canUndo(), "Empty/single selection created an undo operation");
    sameBounds(scene.getEntity(1)->getBounds(), {15, 20, 10, 10});
}

void testOverlappingDistribution() {
    Canvas::CanvasScene scene;
    Commands::CommandHistory history;
    for (int i = 0; i < 3; ++i) {
        scene.addEntity(std::make_shared<Canvas::ImageEntity>(i + 1, "", Canvas::Rect{float(i * 10), 0, 100, 20}));
        scene.select(i + 1, false);
    }
    Canvas::alignSelectedEntities(scene, history, Canvas::NodeAlignMode::DistributeHorizontally, [](const QString&) {});
    for (int i = 0; i < 3; ++i) sameBounds(scene.getEntity(i + 1)->getBounds(), {float(i * 10), 0, 100, 20});
    check(history.canUndo(), "Overlapping distribution lost its undo operation");
}
}

int main(int argc, char** argv) {
    QCoreApplication application(argc, argv);
    try {
        using Mode = Canvas::NodeAlignMode;
        testMode(Mode::Left, {{{-100, 40}, {-100, -20}, {-100, 90}}});
        testMode(Mode::Right, {{{100, 40}, {70, -20}, {90, 90}}});
        testMode(Mode::CenterHorizontal, {{{0, 40}, {-15, -20}, {-5, 90}}});
        testMode(Mode::Top, {{{-100, -20}, {10, -20}, {90, -20}}});
        testMode(Mode::Bottom, {{{-100, 100}, {10, 50}, {90, 90}}});
        testMode(Mode::CenterVertical, {{{-100, 40}, {10, 15}, {90, 35}}});
        testMode(Mode::DistributeHorizontally, {{{-100, 40}, {-20, -20}, {90, 90}}});
        testMode(Mode::DistributeVertically, {{{-100, 60}, {10, -20}, {90, 90}}});
        testSmallSelection();
        testOverlappingDistribution();
        std::cout << "8 alignment modes, undo/redo, spatial index and edge cases passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
