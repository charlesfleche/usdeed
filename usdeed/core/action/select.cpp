#include "usdeed/core/action/select.h"
#include "usdeed/core/context/stage.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/staticTokens.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/collectionAPI.h>
#include <pxr/usd/usd/editContext.h>
#include <pxr/usd/usd/relationship.h>

#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

// The macro of OpenUSD declares it so.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
TF_DEFINE_PUBLIC_TOKENS(SelectTokens, (paths)(operation));

ED_NAMESPACE_CLOSE_SCOPE

// A VtValue gives the TfType of what it holds only for a registered type.
PXR_NAMESPACE_OPEN_SCOPE
TF_REGISTRY_FUNCTION(TfType) { TfType::Define<ED_NS::SelectOperation>(); }
PXR_NAMESPACE_CLOSE_SCOPE

ED_NAMESPACE_OPEN_SCOPE

// Changes the selection. The selection is in the session layer, so that a save
// of the file does not have it.
class SelectAction final : public ActionBase {
public:
  SelectAction() {
    // No default: without prims there is nothing to do.
    AddParameter({.name = SelectTokens->paths,
                  .text = "Prims",
                  .type = TfType::Find<SdfPathVector>()});
    AddParameter({.name = SelectTokens->operation,
                  .text = "Operation",
                  .defaultValue = VtValue(SelectOperation::Replace)});
  }
  // A button gives no prims, so it would do nothing. Run() does not ask.
  [[nodiscard]] static bool CanExecute(Context & /*ctx*/) { return false; }
  ActionResult Execute(Context &ctx) override;
};

ActionResult SelectAction::Execute(Context &ctx) {
  const auto operation = Get<SelectOperation>(SelectTokens->operation);
  const VtValue &given = FindParameter(SelectTokens->paths)->GetValue();
  // No edit, so no entry in the undo stack. Clear needs no prims.
  if (given.IsEmpty() && operation != SelectOperation::Clear) {
    return {.status = ActionStatus::Done};
  }
  const auto stage = GetValidStage(ctx);
  const SdfPathSet selected = StageState::GetSelectedPaths(stage);

  SdfPathSet wanted = selected;
  const auto paths = given.GetWithDefault<SdfPathVector>();
  switch (operation) {
  case SelectOperation::Replace:
    wanted = SdfPathSet(paths.begin(), paths.end());
    break;
  case SelectOperation::Add:
    wanted.insert(paths.begin(), paths.end());
    break;
  case SelectOperation::Remove:
    for (const SdfPath &path : paths) {
      wanted.erase(path);
    }
    break;
  case SelectOperation::Clear:
  default:
    wanted.clear();
    break;
  }
  // No edit, so no entry in the undo stack.
  if (wanted == selected) {
    return {.status = ActionStatus::Done};
  }

  if (!stage->GetSessionLayer()->PermissionToEdit()) {
    return {.status = ActionStatus::Failed,
            .message = "the session layer cannot be edited"};
  }
  const UsdEditContext session(stage, stage->GetSessionLayer());
  const bool set =
      StageState::MakeSelectionCollection(stage).GetIncludesRel().SetTargets(
          {wanted.begin(), wanted.end()});
  return set ? ActionResult{.status = ActionStatus::Done}
             : ActionResult{.status = ActionStatus::Failed,
                            .message = "USD refused the paths to select"};
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::SelectAction)
