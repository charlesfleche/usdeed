#include "usdeed/core/action/activate.h"
#include "usdeed/core/context/stage.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/tf/staticTokens.h>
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

// Activates or deactivates prims, in the layer of the edit target.
class ActivateAction final : public ActionBase {
public:
  [[nodiscard]] std::vector<Parameter> GetParameters() const override {
    return {{.name = ActivateTokens->paths,
             .text = "Prims",
             .value = VtValue(SdfPathVector())},
            {.name = ActivateTokens->operation,
             .text = "Operation",
             .value = VtValue(ActivateOperation::Activate)}};
  }
  // For the selected prims: a caller that gives the prims does not need it.
  [[nodiscard]] bool CanExecute(Context &ctx) const override {
    return !StageState::GetSelectedPaths(GetValidStage(ctx)).empty();
  }
  void Prepare(Context &ctx, Parameters &params) override;
  ActionResult Execute(Context &ctx, const Parameters &params) override;
};

void ActivateAction::Prepare(Context &ctx, Parameters &params) {
  const SdfPathSet selected = StageState::GetSelectedPaths(GetValidStage(ctx));
  params.Set(ActivateTokens->paths,
             VtValue(SdfPathVector(selected.begin(), selected.end())));
}

ActionResult ActivateAction::Execute(Context &ctx, const Parameters &params) {
  const auto stage = GetValidStage(ctx);
  // SetActive() returns true there, and only reports the error.
  if (!stage->GetEditTarget().GetLayer()->PermissionToEdit()) {
    return ActionResult::Failed(
        "the layer of the edit target cannot be edited");
  }
  const auto operation =
      params.Get<ActivateOperation>(ActivateTokens->operation);
  const auto &given = params.Get<SdfPathVector>(ActivateTokens->paths);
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
        return ActionResult::Failed("cannot activate " + path.GetString());
      }
    }
  }
  // Children first: a deactivation removes them from the stage.
  if (operation != ActivateOperation::Activate) {
    for (const SdfPath &path : std::views::reverse(active)) {
      // The predicate of an algorithm would edit the stage.
      // cppcheck-suppress useStlAlgorithm
      if (!stage->GetPrimAtPath(path).SetActive(false)) {
        return ActionResult::Failed("cannot deactivate " + path.GetString());
      }
    }
  }
  return ActionResult::Success();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::ActivateAction)
