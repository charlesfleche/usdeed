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
  virtual ~CommandStack() = default;

  ED_BASE_API void PushCommand(CommandPtrType command);
  ED_BASE_API void Redo();
  ED_BASE_API void Undo();

  [[nodiscard]] ED_BASE_API bool CanRedo() const;
  [[nodiscard]] ED_BASE_API bool CanUndo() const;

  [[nodiscard]] ED_BASE_API const StackType &GetCommands() const;
  [[nodiscard]] ED_BASE_API const CommandBase &GetCurrentCommand() const;

private:
  ED_DISABLE_COPY_AND_ASSIGN(CommandStack);

  [[nodiscard]] CommandBase &CurrentCommand() const;

  IndexType _idx = -1;
  StackType _commands;
};

ED_NAMESPACE_CLOSE_SCOPE
