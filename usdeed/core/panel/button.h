#pragma once

#include "usdeed/core/context/action.h"
#include "usdeed/core/context/dialog.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <imgui.h>

ED_NAMESPACE_OPEN_SCOPE

// The button of an action, disabled when the action cannot run.
inline void ActionButton(Context &ctx, const char *label,
                         const PXR_NS::TfType &type,
                         const ParameterValues &values = {},
                         DialogMode mode = DialogMode::Open) {
  ImGui::BeginDisabled(!CanExecute(ctx, type));
  if (ImGui::Button(label)) {
    ctx.Get<DialogState>().Run(type, values, mode);
  }
  ImGui::EndDisabled();
}

ED_NAMESPACE_CLOSE_SCOPE
