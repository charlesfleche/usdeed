#pragma once

#include "usdeed/ed.h"
#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/state.h>

ED_NAMESPACE_OPEN_SCOPE

class CommandBase;

class CommandState final : public ContextStateBase {
public:
  explicit CommandState(Context &ctx);
  [[nodiscard]] auto GetCommandStack() -> CommandStack &;
  [[nodiscard]] auto GetCommandStack() const -> const CommandStack &;

private:
  CommandStack _commands;
};

ED_NAMESPACE_CLOSE_SCOPE
