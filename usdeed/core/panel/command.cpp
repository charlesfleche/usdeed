#include "usdeed/core/context/command.h"
#include "usdeed/core/panel/layout.h"

#include <usdeed/base/command/registry.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/base/plug/plugin.h>
#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/type.h>

#include <imgui.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class CommandPanel : public PanelBase {
public:
  void Draw(Context &) override;
};

void CommandPanel::Draw(Context & /*ctx*/) {
  SetNextWindowDefaultRect(0.75f, 0.25f, 0.25f, 0.2f);
  ImGui::Begin("Commands");
  auto &registry = CommandRegistry::GetInstance();

  std::set<TfType> types;
  registry.GetAllCommandTypes(types);
  for (auto &&type : types) {
    if (ImGui::Button(registry.GetCommandLabel(type).c_str())) {
      //      ExecuteCommand(ctx, CreateNewCommand(type));
    }
  }

  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::CommandPanel)
