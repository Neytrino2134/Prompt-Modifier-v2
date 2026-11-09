#include "CanvasSelectionActions.h"
#include "CanvasScene.h"
#include "commands/CommandHistory.h"
#include "commands/EntityCommands.h"
#include <algorithm>

namespace Canvas {

void alignSelectedEntities(CanvasScene& scene, Commands::CommandHistory& history,
                           NodeAlignMode mode, const std::function<void(const QString&)>& status) {
    auto selected = scene.getSelectedEntities();
    // Alignment only moves the parent objects: a rectangle mark attached to an image or text frame follows its
    // parent by itself and takes no part (neither moves nor counts for the aligned extent).
    std::erase_if(selected, [&scene](const std::shared_ptr<CanvasEntity>& ent) {
        if (ent->getType() != EntityType::Rectangle)
            return false;
        const auto attached = static_cast<RectangleEntity*>(ent.get())->attachedId;
        return attached && scene.getEntity(attached);
    });
    if (selected.size() < 2) {
        status("Select at least 2 entities to align");
        return;
    }

    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    for (const auto& ent : selected) {
        const auto& b = ent->getBounds();
        minX = std::min(minX, b.left());
        minY = std::min(minY, b.top());
        maxX = std::max(maxX, b.right());
        maxY = std::max(maxY, b.bottom());
    }

    std::vector<Commands::EntityMoveDelta> moves;

    if (mode == NodeAlignMode::Left) {
        for (const auto& ent : selected) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{minX, ent->getBounds().y};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.x = newPos.x;
            scene.updateEntityBounds(ent->getId(), b);
        }
        status("Aligned nodes: Left");
    } else if (mode == NodeAlignMode::Right) {
        for (const auto& ent : selected) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{maxX - ent->getBounds().width, ent->getBounds().y};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.x = newPos.x;
            scene.updateEntityBounds(ent->getId(), b);
        }
        status("Aligned nodes: Right");
    } else if (mode == NodeAlignMode::CenterHorizontal) {
        float centerX = (minX + maxX) * 0.5f;
        for (const auto& ent : selected) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{centerX - ent->getBounds().width * 0.5f, ent->getBounds().y};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.x = newPos.x;
            scene.updateEntityBounds(ent->getId(), b);
        }
        status("Aligned nodes: Center Horizontal");
    } else if (mode == NodeAlignMode::Top) {
        for (const auto& ent : selected) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{ent->getBounds().x, minY};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.y = newPos.y;
            scene.updateEntityBounds(ent->getId(), b);
        }
        status("Aligned nodes: Top");
    } else if (mode == NodeAlignMode::Bottom) {
        for (const auto& ent : selected) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{ent->getBounds().x, maxY - ent->getBounds().height};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.y = newPos.y;
            scene.updateEntityBounds(ent->getId(), b);
        }
        status("Aligned nodes: Bottom");
    } else if (mode == NodeAlignMode::CenterVertical) {
        float centerY = (minY + maxY) * 0.5f;
        for (const auto& ent : selected) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{ent->getBounds().x, centerY - ent->getBounds().height * 0.5f};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.y = newPos.y;
            scene.updateEntityBounds(ent->getId(), b);
        }
        status("Aligned nodes: Center Vertical");
    } else if (mode == NodeAlignMode::DistributeHorizontally) {
        auto sorted = selected;
        std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
            return a->getBounds().x < b->getBounds().x;
        });
        float totalW = 0.0f;
        for (const auto& ent : sorted) totalW += ent->getBounds().width;
        float spacing = (maxX - minX - totalW) / std::max(1, static_cast<int>(sorted.size() - 1));
        float curX = minX;
        for (const auto& ent : sorted) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{curX, ent->getBounds().y};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.x = newPos.x;
            scene.updateEntityBounds(ent->getId(), b);
            curX += ent->getBounds().width + spacing;
        }
        status("Distributed nodes: Horizontally");
    } else if (mode == NodeAlignMode::DistributeVertically) {
        auto sorted = selected;
        std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
            return a->getBounds().y < b->getBounds().y;
        });
        float totalH = 0.0f;
        for (const auto& ent : sorted) totalH += ent->getBounds().height;
        float spacing = (maxY - minY - totalH) / std::max(1, static_cast<int>(sorted.size() - 1));
        float curY = minY;
        for (const auto& ent : sorted) {
            Canvas::Point2D curPos{ent->getBounds().x, ent->getBounds().y};
            Canvas::Point2D newPos{ent->getBounds().x, curY};
            moves.push_back({ent->getId(), curPos, newPos});
            auto b = ent->getBounds(); b.y = newPos.y;
            scene.updateEntityBounds(ent->getId(), b);
            curY += ent->getBounds().height + spacing;
        }
        status("Distributed nodes: Vertically");
    } else if (mode == NodeAlignMode::PackHorizontally || mode == NodeAlignMode::PackVertically) {
        const bool horizontal = mode == NodeAlignMode::PackHorizontally;
        auto sorted = selected;
        std::sort(sorted.begin(), sorted.end(), [&](const auto& a, const auto& b) {
            return horizontal ? a->getBounds().x < b->getBounds().x : a->getBounds().y < b->getBounds().y;
        });
        float cursor = horizontal ? minX : minY;
        for (const auto& ent : sorted) {
            auto b = ent->getBounds();
            Canvas::Point2D curPos{b.x, b.y};
            (horizontal ? b.x : b.y) = cursor;
            moves.push_back({ent->getId(), curPos, {b.x, b.y}});
            scene.updateEntityBounds(ent->getId(), b);
            cursor += horizontal ? b.width : b.height;
        }
        status(horizontal ? "Packed nodes: Left to Right" : "Packed nodes: Top to Bottom");
    }

    if (!moves.empty()) {
        history.executeCommand(std::make_unique<Commands::MoveEntitiesCommand>(&scene, std::move(moves)));
    }
}

} // namespace Canvas
