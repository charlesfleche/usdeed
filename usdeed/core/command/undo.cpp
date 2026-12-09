#include <usdeed/base/command/base.h>
#include <usdeed/base/command/registry.h>
#include <usdeed/base/context/context.h>

#include "usdeed/core/context/command.h"

#include <pxr/base/tf/diagnostic.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class UndoCommand : public CommandBase {
protected:
  virtual void _Do(Context &) override;
  virtual void _Undo(Context &) override;
};

void UndoCommand::_Do(Context &ctx) {
  SetObsolete(true);

  ctx.Get<CommandState>().GetCommandStack().Undo();
}

void UndoCommand::_Undo(Context &) {
  // Undoing an always obsoleted UndoCommand should not be possible
  TF_AXIOM(IsObsolete());
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_COMMAND(ED_NS::UndoCommand)
