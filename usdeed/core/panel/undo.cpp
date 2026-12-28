#include "usdeed/core/context/action.h"
#include "usdeed/core/panel/layout.h"

#include "usdeed/ed.h"
#include <usdeed/base/command/base.h>
#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/pxr.h>

#include <imgui.h>

#include <string>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class UndoPanel final : public PanelBase {
public:
  void Draw(Context &ctx) override;
};

void UndoPanel::Draw(Context &ctx) {
  constexpr PanelRect DefaultRect{
      .left = 0.75F, .top = 0.45F, .width = 0.25F, .height = 0.25F};
  SetNextWindowDefaultRect(DefaultRect);
  if (ImGui::Begin("Undo")) {
    if (ImGui::BeginTable("Undo", 3)) {
      ImGui::TableSetupColumn("Active");
      ImGui::TableSetupColumn("Index");
      ImGui::TableSetupColumn("Command");

      ImGui::TableHeadersRow();

      const auto &stack = ctx.Get<ActionState>().GetCommandStack();

      // No command is current when all of them are undone.
      const CommandBase *current =
          stack.CanUndo() ? &stack.GetCurrentCommand() : nullptr;

      const auto &commands = stack.GetCommands();
      for (auto i = commands.size(); i-- > 0;) {
        const auto &command = commands[i];

        ImGui::TableNextRow();

        int column = -1;

        ImGui::TableSetColumnIndex(++column);
        ImGui::TextUnformatted(command.get() == current ? "*" : "");

        ImGui::TableSetColumnIndex(++column);
        ImGui::TextUnformatted(std::to_string(i).c_str());

        ImGui::TableSetColumnIndex(++column);
        ImGui::TextUnformatted(command->GetText().c_str());
      }

      ImGui::EndTable();
    }
  }

  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::UndoPanel)
