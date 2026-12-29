#include "usdeed/core/panel/select.h"
#include "usdeed/core/action/select.h"
#include "usdeed/core/context/action.h"
#include "usdeed/core/context/selection.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>

#include <imgui.h>

#include <utility>

ED_NAMESPACE_OPEN_SCOPE

void SelectClicked(Context &ctx, const PXR_NS::SdfPath &path) {
  const bool toggle = ImGui::GetIO().KeyCtrl;
  PXR_NS::SdfPathVector paths;
  SelectOperation operation = SelectOperation::Clear;
  if (!path.IsEmpty()) {
    paths.push_back(path);
    operation = SelectOperation::Replace;
    if (toggle) {
      const auto &query = ctx.Get<SelectionState>().GetMembershipQuery();
      operation = static_cast<bool>(query.IsPathIncluded(path))
                      ? SelectOperation::Remove
                      : SelectOperation::Add;
    }
  } else if (toggle) {
    // Nothing to add or to remove.
    return;
  }
  auto select = ActionRegistry::CreateAction(
      PXR_NS::TfType::FindByName("ed::SelectAction"));
  select->SetParameter(SelectTokens->paths, PXR_NS::VtValue(paths));
  select->SetParameter(SelectTokens->operation, PXR_NS::VtValue(operation));
  // Run() reports a failure itself.
  static_cast<void>(ctx.Get<ActionState>().Run(std::move(select)));
}

ED_NAMESPACE_CLOSE_SCOPE
