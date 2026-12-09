#pragma once

#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/state.h>

ED_NAMESPACE_OPEN_SCOPE

class CommandBase;

class CommandState : public ContextStateBase {
public:
  CommandState(Context &);
  CommandStack &GetCommandStack();
  const CommandStack &GetCommandStack() const;

private:
  CommandStack _commands;
};

ED_NAMESPACE_CLOSE_SCOPE
