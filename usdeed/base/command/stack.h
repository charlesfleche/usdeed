#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include "usdeed/base/command/base.h"

#include <memory>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

class CommandStack final {
public:
  using CommandPtrType = std::shared_ptr<CommandBase>;
  using StackType = std::vector<CommandPtrType>;
  using IndexType = StackType::difference_type;

  CommandStack() = default;
  ~CommandStack() = default;

  ED_BASE_API void PushCommand(CommandPtrType command);
  ED_BASE_API void Redo();
  ED_BASE_API void Undo();

  [[nodiscard]] ED_BASE_API auto CanRedo() const -> bool;
  [[nodiscard]] ED_BASE_API auto CanUndo() const -> bool;

  [[nodiscard]] ED_BASE_API auto GetCommands() const -> const StackType &;
  [[nodiscard]] ED_BASE_API auto GetCurrentCommand() const
      -> const CommandBase &;

private:
  ED_DISABLE_COPY_AND_ASSIGN(CommandStack);

  [[nodiscard]] auto CurrentCommand() const -> CommandBase &;

  IndexType _idx = -1;
  StackType _commands;
};

ED_NAMESPACE_CLOSE_SCOPE
