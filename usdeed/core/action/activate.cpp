#include "usdeed/core/action/activate.h"
#include "usdeed/core/context/stage.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/staticTokens.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/editTarget.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/stage.h>

#include <ranges>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

// The macro of OpenUSD declares it so.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
TF_DEFINE_PUBLIC_TOKENS(ActivateTokens, (paths)(operation));

ED_NAMESPACE_CLOSE_SCOPE

// A VtValue gives the TfType of what it holds only for a registered type.
PXR_NAMESPACE_OPEN_SCOPE
TF_REGISTRY_FUNCTION(TfType) { TfType::Define<ED_NS::ActivateOperation>(); }
PXR_NAMESPACE_CLOSE_SCOPE

ED_NAMESPACE_OPEN_SCOPE

// Activates or deactivates prims, in the layer of the edit target.
class ActivateAction final : public ActionBase {
public:
  ActivateAction() {
    AddParameter({.name = ActivateTokens->paths,
                  .text = "Prims",
                  .type = TfType::Find<SdfPathVector>()});
    AddParameter({.name = ActivateTokens->operation,
                  .text = "Operation",
                  .value = VtValue(ActivateOperation::Activate)});
  }
  // For the selected prims: a caller that gives the prims does not need it.
  [[nodiscard]] static bool CanExecute(Context &ctx) {
    return !StageState::GetSelectedPaths(GetValidStage(ctx)).empty();
  }
  ActionResult Execute(Context &ctx) override;
};

ActionResult ActivateAction::Execute(Context &ctx) {
  if (auto needs = NeedsInputFor({ActivateTokens->operation})) {
    return *needs;
  }
  const auto stage = GetValidStage(ctx);
  // SetActive() returns true there, and only reports the error.
  if (!stage->GetEditTarget().GetLayer()->PermissionToEdit()) {
    return {.status = ActionStatus::Failed,
            .message = "the layer of the edit target cannot be edited"};
  }
  // The selected prims by default. They stay, also when the selection changes.
  if (FindParameter(ActivateTokens->paths)->GetValue().IsEmpty()) {
    const SdfPathSet selected = StageState::GetSelectedPaths(stage);
    SetParameter(ActivateTokens->paths,
                 VtValue(SdfPathVector(selected.begin(), selected.end())));
  }
  const auto operation = Get<ActivateOperation>(ActivateTokens->operation);
  const auto &given = Get<SdfPathVector>(ActivateTokens->paths);
  // Each prim once, and each parent before its children.
  const SdfPathSet paths(given.begin(), given.end());
  // The prims that are active before any edit. An inactive parent has no
  // children on the stage.
  SdfPathVector active;
  for (const SdfPath &path : paths) {
    const UsdPrim prim = stage->GetPrimAtPath(path);
    if (prim && prim.IsActive()) {
      active.push_back(path);
    }
  }
  // Parents first: a child comes on the stage with its parent. A selected prim
  // can also be removed: it is not on the stage.
  if (operation != ActivateOperation::Deactivate) {
    for (const SdfPath &path : paths) {
      const UsdPrim prim = stage->GetPrimAtPath(path);
      if (prim && !prim.IsActive() && !prim.SetActive(true)) {
        return {.status = ActionStatus::Failed,
                .message = "cannot activate " + path.GetString()};
      }
    }
  }
  // Children first: a deactivation removes them from the stage.
  if (operation != ActivateOperation::Activate) {
    for (const SdfPath &path : std::views::reverse(active)) {
      // cppcheck wants std::any_of here. Its test function would then
      // deactivate the prims, and a reader expects a test to edit nothing.
      // cppcheck-suppress useStlAlgorithm
      if (!stage->GetPrimAtPath(path).SetActive(false)) {
        return {.status = ActionStatus::Failed,
                .message = "cannot deactivate " + path.GetString()};
      }
    }
  }
  return {.status = ActionStatus::Done};
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::ActivateAction)
