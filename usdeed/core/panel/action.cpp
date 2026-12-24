#include "usdeed/core/panel/layout.h"

#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <imgui.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class ActionPanel : public PanelBase {
public:
  void Draw(Context &) override;
};

void ActionPanel::Draw(Context &ctx) {
  SetNextWindowDefaultRect(0.75f, 0.0f, 0.25f, 0.25f);
  ImGui::Begin("Actions");
  auto &registry = ActionRegistry::GetInstance();

  std::set<TfType> types;
  registry.GetAllActionTypes(types);
  for (auto &&type : types) {
    if (ImGui::Button(registry.GetActionLabel(type).c_str())) {
      registry.GetAction(type).Execute(ctx);
    }
  }

  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::ActionPanel)
