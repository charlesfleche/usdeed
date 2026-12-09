#pragma once

#include "usdeed/ed.h"

#include "usdeed/base/command/base.h"

#include <memory>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

class CommandStack {
public:
  typedef std::shared_ptr<CommandBase> CommandPtrType;
  typedef std::vector<CommandPtrType> StackType;
  typedef StackType::difference_type IndexType;

  CommandStack() = default;
  virtual ~CommandStack() = default;

  void PushCommand(CommandPtrType);
  void Redo();
  void Undo();

  bool CanRedo() const;
  bool CanUndo() const;

  const StackType &GetCommands() const;
  const CommandBase &GetCurrentCommand() const;

private:
  ED_DISABLE_COPY_AND_ASSIGN(CommandStack);

  IndexType GetCurrentIndex() const;
  CommandBase &GetCurrentCommand();

  IndexType _idx = -1;
  StackType _commands;
};

ED_NAMESPACE_CLOSE_SCOPE
