#pragma once

#include "ICommand.h"
#include "../canvas/CanvasScene.h"
#include <memory>

namespace Commands {

// Drawing, cutting or deleting mind-map arrows is one history entry.
class ChangeArrowsCommand : public ICommand {
public:
    using Arrows = std::vector<std::shared_ptr<Canvas::CanvasArrow>>;
    ChangeArrowsCommand(Canvas::CanvasScene* scene, Arrows removed, Arrows added, std::string name)
        : m_scene(scene), m_removed(std::move(removed)), m_added(std::move(added)), m_name(std::move(name)) {}
    void execute() override {
        for (const auto& a : m_removed) { a->selected = a->cutTarget = false; m_scene->removeArrow(a->id); }
        for (const auto& a : m_added) m_scene->addArrow(a);
    }
    void undo() override {
        for (const auto& a : m_added) m_scene->removeArrow(a->id);
        for (const auto& a : m_removed) m_scene->addArrow(a);
    }
    std::string getName() const override { return m_name; }

private:
    Canvas::CanvasScene* m_scene;
    Arrows m_removed, m_added;
    std::string m_name;
};

class SetArrowStyleCommand : public ICommand {
public:
    SetArrowStyleCommand(std::vector<std::shared_ptr<Canvas::CanvasArrow>> arrows, Canvas::ArrowStyle style)
        : m_arrows(std::move(arrows)), m_style(style) {
        for (const auto& a : m_arrows) m_old.push_back(a->style);
    }
    void execute() override {
        for (const auto& a : m_arrows) a->style = m_style;
    }
    void undo() override {
        for (size_t i = 0; i < m_arrows.size(); ++i) m_arrows[i]->style = m_old[i];
    }
    std::string getName() const override { return "Arrow Style"; }

private:
    std::vector<std::shared_ptr<Canvas::CanvasArrow>> m_arrows;
    std::vector<Canvas::ArrowStyle> m_old;
    Canvas::ArrowStyle m_style;
};

class SetArrowColorCommand : public ICommand {
public:
    SetArrowColorCommand(std::vector<std::shared_ptr<Canvas::CanvasArrow>> arrows, DirectX::XMFLOAT4 color)
        : m_arrows(std::move(arrows)), m_color(color) {
        for (const auto& a : m_arrows) m_old.push_back(a->color);
    }
    void execute() override {
        for (const auto& a : m_arrows) a->color = m_color;
    }
    void undo() override {
        for (size_t i = 0; i < m_arrows.size(); ++i) m_arrows[i]->color = m_old[i];
    }
    std::string getName() const override { return "Arrow Color"; }

private:
    std::vector<std::shared_ptr<Canvas::CanvasArrow>> m_arrows;
    std::vector<DirectX::XMFLOAT4> m_old;
    DirectX::XMFLOAT4 m_color;
};

// Re-attaching or moving one end of an arrow (Edit tool drag on the start dot or the tip).
class SetArrowEndsCommand : public ICommand {
public:
    SetArrowEndsCommand(std::shared_ptr<Canvas::CanvasArrow> arrow, const Canvas::CanvasArrow& before,
                        const Canvas::CanvasArrow& after)
        : m_arrow(std::move(arrow)), m_before(before), m_after(after) {}
    void execute() override { apply(m_after); }
    void undo() override { apply(m_before); }
    std::string getName() const override { return "Move Arrow End"; }

private:
    void apply(const Canvas::CanvasArrow& s) {
        m_arrow->fromId = s.fromId;
        m_arrow->toId = s.toId;
        m_arrow->fromPoint = s.fromPoint;
        m_arrow->toPoint = s.toPoint;
    }
    std::shared_ptr<Canvas::CanvasArrow> m_arrow;
    Canvas::CanvasArrow m_before, m_after;
};

// Swaps the start and the tip; doing it twice restores the arrow, so undo is the same operation.
class ReverseArrowsCommand : public ICommand {
public:
    explicit ReverseArrowsCommand(std::vector<std::shared_ptr<Canvas::CanvasArrow>> arrows)
        : m_arrows(std::move(arrows)) {}
    void execute() override {
        for (const auto& a : m_arrows) {
            std::swap(a->fromId, a->toId);
            std::swap(a->fromPoint, a->toPoint);
        }
    }
    void undo() override { execute(); }
    std::string getName() const override { return "Reverse Arrows"; }

private:
    std::vector<std::shared_ptr<Canvas::CanvasArrow>> m_arrows;
};

} // namespace Commands
