#pragma once

#include <string>
#include <vector>
#include <memory>

namespace Commands {

class ICommand {
public:
    virtual ~ICommand() = default;

    virtual void execute() = 0;
    virtual void undo() = 0;
    virtual void redo() { execute(); }

    virtual std::string getName() const = 0;
};

class CompositeCommand : public ICommand {
public:
    explicit CompositeCommand(std::string name) : m_name(std::move(name)) {}
    void add(std::unique_ptr<ICommand> command) {if(command) m_commands.push_back(std::move(command));}
    void execute() override {for(auto& command:m_commands) command->execute();}
    void undo() override {for(auto it=m_commands.rbegin();it!=m_commands.rend();++it) (*it)->undo();}
    std::string getName() const override {return m_name;}
private:
    std::string m_name; std::vector<std::unique_ptr<ICommand>> m_commands;
};

} // namespace Commands
