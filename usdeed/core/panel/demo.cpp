#include "usdeed/core/action/activate.h"
#include "usdeed/core/action/sphere.h"
#include "usdeed/core/action/types.h"
#include "usdeed/core/panel/button.h"
#include "usdeed/core/panel/layout.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <imgui.h>

#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

// A button of the demo panel: an action, maybe with values of its parameters.
struct Entry final {
  const char *label;
  // Of ActionTypeTokens.
  TfToken type;
  // Sets the parameters of the new action. By default, none.
  void (*configure)(ActionBase &) = [](ActionBase &) {};
};

} // namespace

// Buttons for actions, chosen in the code.
class DemoPanel final : public PanelBase {
public:
  void Draw(Context &ctx) override;
};

void DemoPanel::Draw(Context &ctx) {
  constexpr PanelRect DefaultRect{
      .left = 0.75F, .top = 0.25F, .width = 0.25F, .height = 0.2F};
  SetNextWindowDefaultRect(DefaultRect);
  if (ImGui::Begin("Demo")) {
    // Made at the first draw, not at the load of the plugin.
    static const std::vector<Entry> entries = {
        {.label = "Create Sphere", .type = ActionTypeTokens->addSphere},
        {.label = "Create Sphere (2m)",
         .type = ActionTypeTokens->addSphere,
         .configure =
             [](ActionBase &action) {
               constexpr double Radius = 2.0;
               action.SetParameter(SphereTokens->radius, VtValue(Radius));
             }},
        {.label = "Toggle Active",
         .type = ActionTypeTokens->activate,
         .configure =
             [](ActionBase &action) {
               action.SetParameter(ActivateTokens->operation,
                                   VtValue(ActivateOperation::Toggle));
             }},
        {.label = "Undo", .type = ActionTypeTokens->undo},
        {.label = "Redo", .type = ActionTypeTokens->redo},
    };
    for (const Entry &entry : entries) {
      const TfType type = TfType::FindByName(entry.type.GetString());
      ActionButton(ctx, entry.label, type, [&type, &entry] {
        auto action = ActionRegistry::CreateAction(type);
        entry.configure(*action);
        return action;
      });
    }
  }
  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::DemoPanel)
