#include "usdeed/core/context/action.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/pxr.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class UndoAction final : public ActionBase {
public:
  ActionResult Execute(Context &ctx, const Parameters & /*params*/) override {
    return ctx.Get<ActionState>().Undo();
  }
};

class RedoAction final : public ActionBase {
public:
  ActionResult Execute(Context &ctx, const Parameters & /*params*/) override {
    return ctx.Get<ActionState>().Redo();
  }
};

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::UndoAction)
REGISTER_ACTION(ED_NS::RedoAction)
