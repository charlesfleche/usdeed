#pragma once

#include "usdeed/core/action/select.h"
#include "usdeed/core/context/dialog.h"
#include "usdeed/core/context/selection.h"
#include "usdeed/ed.h"
#include <usdeed/base/context/context.h>

#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>

#include <imgui.h>

ED_NAMESPACE_OPEN_SCOPE

// A click of the user on a prim, or on nothing with an empty path. It runs the
// Select action: the click selects the prim, and Ctrl and the click adds or
// removes it.
inline void SelectClicked(Context &ctx, const PXR_NS::SdfPath &path) {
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
  // All the values are here: no dialog.
  ctx.Get<DialogState>().Run(
      PXR_NS::TfType::FindByName("ed::SelectAction"),
      {{SelectTokens->paths, PXR_NS::VtValue(paths)},
       {SelectTokens->operation, PXR_NS::VtValue(operation)}},
      DialogMode::Skip);
}

ED_NAMESPACE_CLOSE_SCOPE
