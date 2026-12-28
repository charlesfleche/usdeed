#include "usdeed/core/action/activate.h"
#include "usdeed/core/action/sphere.h"
#include "usdeed/core/context/dialog.h"
#include "usdeed/core/panel/button.h"
#include "usdeed/core/panel/layout.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/parameter.h>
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

// A button of the demo panel: an action, with some values, with or without the
// dialog.
struct Entry final {
  const char *label;
  // The name of the TfType of the action.
  const char *type;
  ParameterValues values;
  DialogMode mode = DialogMode::Open;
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
        {.label = "Create Sphere", .type = "ed::AddSphereAction", .values = {}},
        {.label = "Create Sphere (2m)",
         .type = "ed::AddSphereAction",
         .values = {{SphereTokens->radius, VtValue(2.0)}},
         .mode = DialogMode::Skip},
        {.label = "Toggle Active",
         .type = "ed::ActivateAction",
         .values = {{ActivateTokens->operation,
                     VtValue(ActivateOperation::Toggle)}},
         .mode = DialogMode::Skip},
        {.label = "Undo", .type = "ed::UndoAction", .values = {}},
        {.label = "Redo", .type = "ed::RedoAction", .values = {}},
    };
    for (const Entry &entry : entries) {
      ActionButton(ctx, entry.label, TfType::FindByName(entry.type),
                   entry.values, entry.mode);
    }
  }
  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::DemoPanel)
