#pragma once

#include "ICommand.h"
#include <vector>
#include <memory>
#include <functional>

namespace Commands {

class CommandHistory {
public:
    explicit CommandHistory(size_t maxHistory = 100);

    void executeCommand(std::unique_ptr<ICommand> command);
    bool canUndo() const;
    bool canRedo() const;
    void undo();
    void redo();
    void clear();

    using StateChangeCallback = std::function<void()>;
    void setOnHistoryChanged(StateChangeCallback cb) { m_onHistoryChanged = cb; }

private:
    void notifyChanged();

    std::vector<std::unique_ptr<ICommand>> m_history;
    size_t m_currentIndex{0};
    size_t m_maxHistory{100};
    StateChangeCallback m_onHistoryChanged;
};

} // namespace Commands
