#include "usdeed/core/context/command.h"
#include "usdeed/core/panel/layout.h"

#include "usdeed/ed.h"
#include <usdeed/base/command/registry.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/base/plug/plugin.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <imgui.h>

#include <set>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class CommandPanel final : public PanelBase {
public:
  void Draw(Context &ctx) override;
};

void CommandPanel::Draw(Context & /*ctx*/) {
  constexpr PanelRect DefaultRect{
      .left = 0.75F, .top = 0.25F, .width = 0.25F, .height = 0.2F};
  SetNextWindowDefaultRect(DefaultRect);
  ImGui::Begin("Commands");

  std::set<TfType> types;
  CommandRegistry::GetAllCommandTypes(types);
  for (auto &&type : types) {
    if (ImGui::Button(CommandRegistry::GetCommandLabel(type).c_str())) {
      //      ExecuteCommand(ctx, CreateNewCommand(type));
    }
  }

  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::CommandPanel)
