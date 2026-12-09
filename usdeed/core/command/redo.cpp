#include <usdeed/base/command/base.h>
#include <usdeed/base/command/registry.h>
#include <usdeed/base/context/context.h>

#include "usdeed/core/context/command.h"

#include <pxr/base/tf/diagnostic.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class RedoCommand : public CommandBase {
public:
  RedoCommand() = default;
  virtual ~RedoCommand() = default;

protected:
  virtual void _Do(Context &) override;
  virtual void _Undo(Context &) override;
};

void RedoCommand::_Do(Context &ctx) {
  SetObsolete(true);

  ctx.Get<CommandState>().GetCommandStack().Redo();
}

void RedoCommand::_Undo(Context &) {
  TF_AXIOM(IsObsolete());
  TF_CODING_ERROR(
      "Undoing an always obsoleted RedoCommand should not be possible");
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_COMMAND(ED_NS::RedoCommand)
