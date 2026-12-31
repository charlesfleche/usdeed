#include "usdeed/core/action/tool.h"
#include "usdeed/core/action/types.h"
#include "usdeed/core/context/tool.h"
#include "usdeed/core/panel/button.h"
#include "usdeed/core/panel/layout.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>
#include <usdeed/base/tool/registry.h>

#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <imgui.h>

#include <set>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

// A button for each tool. The active one is drawn as pressed, and a click on it
// turns it off.
class ToolPanel final : public PanelBase {
public:
  void Draw(Context &ctx) override;
};

void ToolPanel::Draw(Context &ctx) {
  constexpr PanelRect DefaultRect{
      .left = 0.65F, .top = 0.55F, .width = 0.1F, .height = 0.15F};
  SetNextWindowDefaultRect(DefaultRect);
  if (ImGui::Begin("Tools")) {
    const TfType action =
        TfType::FindByName(ActionTypeTokens->setActiveTool.GetString());
    std::set<TfType> types;
    ToolRegistry::GetAllToolTypes(types);
    for (const TfType &type : types) {
      // A copy: the click changes the active type before the style is popped.
      const bool active = ctx.Get<ToolState>().GetActiveType() == type;
      if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button,
                              ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
      }
      ActionButton(
          ctx, ToolRegistry::GetToolLabel(type).c_str(), action,
          [&action, &type, active] {
            auto run = ActionRegistry::CreateAction(action);
            run->SetParameter(
                SetActiveToolTokens->tool,
                VtValue(active ? TfToken() : TfToken(type.GetTypeName())));
            return run;
          });
      if (active) {
        ImGui::PopStyleColor();
      }
    }
  }
  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::ToolPanel)
