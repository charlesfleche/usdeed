#pragma once

#include "usdeed/ed.h"

#include "usdeed/base/command/base.h"

#include <memory>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

class CommandStack {
public:
  using CommandPtrType = std::shared_ptr<CommandBase>;
  using StackType = std::vector<CommandPtrType>;
  using IndexType = StackType::difference_type;

  CommandStack() = default;
  virtual ~CommandStack() = default;

  void PushCommand(CommandPtrType command);
  void Redo();
  void Undo();

  [[nodiscard]] bool CanRedo() const;
  [[nodiscard]] bool CanUndo() const;

  [[nodiscard]] const StackType &GetCommands() const;
  [[nodiscard]] const CommandBase &GetCurrentCommand() const;

private:
  ED_DISABLE_COPY_AND_ASSIGN(CommandStack);

  [[nodiscard]] CommandBase &CurrentCommand() const;

  IndexType _idx = -1;
  StackType _commands;
};

ED_NAMESPACE_CLOSE_SCOPE
