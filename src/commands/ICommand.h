#pragma once

#include <string>

namespace Commands {

class ICommand {
public:
    virtual ~ICommand() = default;

    virtual void execute() = 0;
    virtual void undo() = 0;
    virtual void redo() { execute(); }

    virtual std::string getName() const = 0;
};

} // namespace Commands
