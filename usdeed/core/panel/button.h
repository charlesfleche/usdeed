#pragma once

#include "usdeed/core/context/action.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <imgui.h>

#include <functional>
#include <memory>

ED_NAMESPACE_OPEN_SCOPE

// The button of an action of `type`, disabled when the action cannot run. A
// click calls `make`, and runs the action that it returns, with the parameters
// that `make` set on it.
inline void
ActionButton(Context &ctx, const char *label, const PXR_NS::TfType &type,
             const std::function<std::unique_ptr<ActionBase>()> &make) {
  ImGui::BeginDisabled(!CanExecute(ctx, type));
  // Not the free function: a click may load the plugin of the action.
  if (ImGui::Button(label) && ActionRegistry::CanExecute(ctx, type)) {
    // Run() reports a failure itself.
    static_cast<void>(ctx.Get<ActionState>().Run(make()));
  }
  ImGui::EndDisabled();
}

ED_NAMESPACE_CLOSE_SCOPE
