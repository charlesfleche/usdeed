#include "usdeed/core/context/command.h"
#include "usdeed/base/context/state.h"
#include "usdeed/ed.h"
#include <usdeed/base/command/stack.h>

#include <usdeed/base/context/context.h>
#include <usdeed/base/context/stateregistry.h>

#include <pxr/pxr.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

CommandState::CommandState(Context &ctx) : ContextStateBase(ctx) {}

auto CommandState::GetCommandStack() -> CommandStack & { return _commands; }

auto CommandState::GetCommandStack() const -> const CommandStack & {
  return _commands;
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::CommandState)
