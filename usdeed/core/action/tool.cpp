#include "usdeed/core/action/tool.h"
#include "usdeed/core/context/tool.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/tf/staticTokens.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

// The macro of OpenUSD declares it so.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
TF_DEFINE_PUBLIC_TOKENS(SetActiveToolTokens, (tool));

// Starts and stops a tool. It edits no layer, so it has no undo entry.
class SetActiveToolAction final : public ActionBase {
public:
  SetActiveToolAction() {
    AddParameter({.name = SetActiveToolTokens->tool,
                  .text = "Tool",
                  .type = TfType::Find<TfToken>()});
  }
  [[nodiscard]] static bool CanExecute(Context & /*ctx*/) { return true; }
  ActionResult Execute(Context &ctx) override;
};

ActionResult SetActiveToolAction::Execute(Context &ctx) {
  // No default: a run of the action without a name, for example from the
  // Actions panel, does not turn the tool off.
  if (FindParameter(SetActiveToolTokens->tool)->GetValue().IsEmpty()) {
    return {.status = ActionStatus::Failed, .message = "no tool is given"};
  }
  const auto &name = Get<TfToken>(SetActiveToolTokens->tool);
  if (!ctx.Get<ToolState>().SetActive(name)) {
    return {.status = ActionStatus::Failed,
            .message = name.GetString() + " is not a tool"};
  }
  return {.status = ActionStatus::Done};
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::SetActiveToolAction)
