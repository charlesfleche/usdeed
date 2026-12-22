#include "usdeed/core/context/command.h"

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

class CommandPanel : public PanelBase {
public:
  void Draw(Context &ctx) override;
};

void CommandPanel::Draw(Context & /*ctx*/) {
  ImGui::Begin("Commands");
  const auto &registry = CommandRegistry::GetInstance();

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
