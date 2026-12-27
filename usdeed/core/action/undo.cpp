#include "usdeed/core/context/command.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/context.h>

#include <pxr/pxr.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class UndoAction final : public ActionBase {
public:
  ActionResult Execute(Context &ctx) override {
    ctx.Get<CommandState>().GetCommandStack().Undo();
    return ActionResult::Success;
  }
  [[nodiscard]] bool IsRecorded() const override { return false; }
};

class RedoAction final : public ActionBase {
public:
  ActionResult Execute(Context &ctx) override {
    ctx.Get<CommandState>().GetCommandStack().Redo();
    return ActionResult::Success;
  }
  [[nodiscard]] bool IsRecorded() const override { return false; }
};

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::UndoAction)
REGISTER_ACTION(ED_NS::RedoAction)
