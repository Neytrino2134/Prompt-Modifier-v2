#include "CommandHistory.h"

namespace Commands {

CommandHistory::CommandHistory(size_t maxHistory)
    : m_maxHistory(maxHistory > 0 ? maxHistory : 50) {
}

void CommandHistory::executeCommand(std::unique_ptr<ICommand> command) {
    if (!command) return;

    command->execute();

    // Truncate any redo branches beyond current index
    if (m_currentIndex < m_history.size()) {
        m_history.erase(m_history.begin() + m_currentIndex, m_history.end());
    }

    m_history.push_back(std::move(command));
    m_currentIndex = m_history.size();

    // Limit depth
    if (m_history.size() > m_maxHistory) {
        m_history.erase(m_history.begin());
        m_currentIndex = m_history.size();
    }

    notifyChanged();
}

bool CommandHistory::canUndo() const {
    return m_currentIndex > 0;
}

bool CommandHistory::canRedo() const {
    return m_currentIndex < m_history.size();
}

void CommandHistory::undo() {
    if (!canUndo()) return;

    m_currentIndex--;
    m_history[m_currentIndex]->undo();
    notifyChanged();
}

void CommandHistory::redo() {
    if (!canRedo()) return;

    m_history[m_currentIndex]->redo();
    m_currentIndex++;
    notifyChanged();
}

void CommandHistory::clear() {
    m_history.clear();
    m_currentIndex = 0;
    notifyChanged();
}

void CommandHistory::notifyChanged() {
    if (m_onHistoryChanged) {
        m_onHistoryChanged();
    }
}

} // namespace Commands
