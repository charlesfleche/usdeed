#include "usdeed/core/action/select.h"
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
#include <pxr/usd/usd/collectionAPI.h>
#include <pxr/usd/usd/editContext.h>
#include <pxr/usd/usd/relationship.h>

#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

// The macro of OpenUSD declares it so.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
TF_DEFINE_PUBLIC_TOKENS(SelectTokens, (paths)(operation));

// Changes the selection. The selection is in the session layer, so that a save
// of the file does not have it.
class SelectAction final : public ActionBase {
public:
  [[nodiscard]] std::vector<Parameter> GetParameters() const override {
    return {{.name = SelectTokens->paths,
             .text = "Prims",
             .value = VtValue(SdfPathVector())},
            {.name = SelectTokens->operation,
             .text = "Operation",
             .value = VtValue(SelectOperation::Replace)}};
  }
  ActionResult Execute(Context &ctx, const Parameters &params) override;
};

ActionResult SelectAction::Execute(Context &ctx, const Parameters &params) {
  const auto stage = GetValidStage(ctx);
  SdfPathVector targets;
  if (const auto collection = StageState::GetSelectionCollection(stage)) {
    collection.GetIncludesRel().GetTargets(&targets);
  }
  const SdfPathSet selected(targets.begin(), targets.end());

  SdfPathSet wanted = selected;
  const auto &paths = params.Get<SdfPathVector>(SelectTokens->paths);
  switch (params.Get<SelectOperation>(SelectTokens->operation)) {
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
    return ActionResult::Success;
  }

  if (!stage->GetSessionLayer()->PermissionToEdit()) {
    return ActionResult::Failed;
  }
  const UsdEditContext session(stage, stage->GetSessionLayer());
  const bool set =
      StageState::MakeSelectionCollection(stage).GetIncludesRel().SetTargets(
          {wanted.begin(), wanted.end()});
  return set ? ActionResult::Success : ActionResult::Failed;
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::SelectAction)
