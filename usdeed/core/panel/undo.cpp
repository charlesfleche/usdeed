#include "usdeed/core/context/command.h"

#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/base/tf/diagnosticBase.h>

#include <imgui.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class UndoPanel : public PanelBase {
public:
  void Draw(Context &) override;
};

void UndoPanel::Draw(Context &ctx) {
  if (ImGui::Begin("Undo")) {
    if (ImGui::BeginTable("Undo", 3)) {
      ImGui::TableSetupColumn("Active");
      ImGui::TableSetupColumn("Index");
      ImGui::TableSetupColumn("Command");

      ImGui::TableHeadersRow();

      const auto &stack = ctx.Get<CommandState>().GetCommandStack();

      // No command is current when all of them are undone.
      const CommandBase *current =
          stack.CanUndo() ? &stack.GetCurrentCommand() : nullptr;

      const auto &commands = stack.GetCommands();
      for (auto i = commands.size(); i-- > 0;) {
        const auto &command = commands[i];

        ImGui::TableNextRow();

        int column = -1;

        ImGui::TableSetColumnIndex(++column);
        ImGui::Text("%s", command.get() == current ? "*" : "");

        ImGui::TableSetColumnIndex(++column);
        ImGui::Text("%zu", i);

        ImGui::TableSetColumnIndex(++column);
        ImGui::Text("%s", command->GetText().c_str());
      }

      ImGui::EndTable();
    }
  }

  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::UndoPanel)
