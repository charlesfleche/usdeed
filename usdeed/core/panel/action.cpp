#include "usdeed/core/panel/button.h"
#include "usdeed/core/panel/layout.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <imgui.h>

#include <map>
#include <set>
#include <string>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class ActionPanel final : public PanelBase {
public:
  void Draw(Context &ctx) override;
};

void ActionPanel::Draw(Context &ctx) {
  constexpr PanelRect DefaultRect{
      .left = 0.75F, .top = 0.0F, .width = 0.25F, .height = 0.25F};
  SetNextWindowDefaultRect(DefaultRect);
  ImGui::Begin("Actions");
  std::set<TfType> types;
  ActionRegistry::GetAllActionTypes(types);
  // The set is in the order of the addresses that TfType compares, which
  // changes from one build to another: sort by label. Two actions can have the
  // same label: keep both.
  std::multimap<std::string, TfType> buttons;
  for (auto &&type : types) {
    buttons.emplace(ActionRegistry::GetActionLabel(type), type);
  }
  for (const auto &[label, type] : buttons) {
    ActionButton(ctx, label.c_str(), type,
                 [&type] { return ActionRegistry::CreateAction(type); });
  }

  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::ActionPanel)
