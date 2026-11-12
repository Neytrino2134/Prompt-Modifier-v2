#include "CanvasSelectionActions.h"
#include "CanvasScene.h"
#include "commands/CommandHistory.h"
#include "commands/EntityCommands.h"
#include <algorithm>
#include <cmath>
#include <numeric>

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
    } else if (mode == NodeAlignMode::Optimize) {
        // Gravity towards the top-left corner of the selection: objects with nothing before them end up flush with
        // the left / top edge, every other one slides left and up until it touches the previous objects.
        struct Item {
            std::shared_ptr<CanvasEntity> entity;
            Canvas::Rect rect;
            Canvas::Point2D start;
        };
        std::vector<Item> items;
        for (const auto& ent : selected) {
            const auto b = ent->getBounds();
            items.push_back({ent, b, {b.x, b.y}});
        }
        constexpr float eps = 0.01f;
        const auto overlaps = [eps](float a0, float a1, float b0, float b1) { return a0 < b1 - eps && b0 < a1 - eps; };
        std::vector<size_t> order(items.size());
        // Protection against overlaps: when one object has moved onto another, the left / upper one keeps its place
        // and pushes the neighbour right or down (the shorter way) until nothing overlaps any more.
        {
            std::iota(order.begin(), order.end(), size_t(0));
            std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
                const auto& ra = items[a].rect;
                const auto& rb = items[b].rect;
                return ra.x != rb.x ? ra.x < rb.x : ra.y < rb.y;
            });
            for (size_t later = 1; later < order.size(); ++later) {
                auto& moving = items[order[later]].rect;
                for (int attempt = 0; attempt < 64; ++attempt) {
                    bool pushed = false;
                    for (size_t earlier = 0; earlier < later; ++earlier) {
                        const auto& fixed = items[order[earlier]].rect;
                        if (!overlaps(fixed.left(), fixed.right(), moving.left(), moving.right()) ||
                            !overlaps(fixed.top(), fixed.bottom(), moving.top(), moving.bottom()))
                            continue;
                        const float right = fixed.right() - moving.x, down = fixed.bottom() - moving.y;
                        (right <= down ? moving.x : moving.y) += right <= down ? right : down;
                        pushed = true;
                    }
                    if (!pushed)
                        break;
                }
            }
        }
        for (int pass = 0; pass < 64; ++pass) {
            bool moved = false;
            for (const bool horizontal : {true, false}) {
                std::iota(order.begin(), order.end(), size_t(0));
                std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
                    return horizontal ? items[a].rect.x < items[b].rect.x : items[a].rect.y < items[b].rect.y;
                });
                for (const size_t i : order) {
                    auto& r = items[i].rect;
                    float limit = horizontal ? minX : minY;
                    for (size_t j = 0; j < items.size(); ++j) {
                        if (j == i)
                            continue;
                        const auto& o = items[j].rect;
                        if (horizontal) {
                            if (o.right() <= r.x + eps && overlaps(o.top(), o.bottom(), r.top(), r.bottom()))
                                limit = std::max(limit, o.right());
                        } else if (o.bottom() <= r.y + eps && overlaps(o.left(), o.right(), r.left(), r.right())) {
                            limit = std::max(limit, o.bottom());
                        }
                    }
                    float& coordinate = horizontal ? r.x : r.y;
                    if (limit < coordinate - eps) {
                        coordinate = limit;
                        moved = true;
                    }
                }
            }
            if (!moved)
                break;
        }
        for (const auto& item : items) {
            if (std::abs(item.rect.x - item.start.x) < eps && std::abs(item.rect.y - item.start.y) < eps)
                continue;
            moves.push_back({item.entity->getId(), item.start, {item.rect.x, item.rect.y}});
            auto b = item.entity->getBounds();
            b.x = item.rect.x;
            b.y = item.rect.y;
            scene.updateEntityBounds(item.entity->getId(), b);
        }
        status("Optimized layout: packed to the top-left");
    }

    if (!moves.empty()) {
        history.executeCommand(std::make_unique<Commands::MoveEntitiesCommand>(&scene, std::move(moves)));
    }
}

} // namespace Canvas
