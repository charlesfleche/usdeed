#pragma once

#include "usdeed/core/context/action.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <imgui.h>

#include <utility>

ED_NAMESPACE_OPEN_SCOPE

// The button of an action, disabled when the action cannot run. `name` is a
// parameter to set on it, or empty.
inline void ActionButton(Context &ctx, const char *label,
                         const PXR_NS::TfType &type,
                         const PXR_NS::TfToken &name = {},
                         const PXR_NS::VtValue &value = {}) {
  ImGui::BeginDisabled(!CanExecute(ctx, type));
  // Not the free function: a click may load the plugin of the action.
  if (ImGui::Button(label) && ActionRegistry::CanExecute(ctx, type)) {
    auto action = ActionRegistry::CreateAction(type);
    if (!name.IsEmpty()) {
      action->SetParameter(name, value);
    }
    // Run() reports a failure itself.
    static_cast<void>(ctx.Get<ActionState>().Run(std::move(action)));
  }
  ImGui::EndDisabled();
}

ED_NAMESPACE_CLOSE_SCOPE
