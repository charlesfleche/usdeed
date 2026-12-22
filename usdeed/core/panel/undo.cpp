#include "usdeed/core/context/command.h"

#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/base/tf/diagnosticBase.h>

#include <imgui.h>

#include <ranges>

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

      for (const auto &[i, command] :
           std::views::enumerate(stack.GetCommands()) | std::views::reverse) {
        ImGui::TableNextRow();

        int column = -1;

        ImGui::TableSetColumnIndex(++column);
        // No command is current when all of them are undone.
        ImGui::Text("%s", stack.CanUndo() &&
                                  &(*command) == &(stack.GetCurrentCommand())
                              ? "*"
                              : "");

        ImGui::TableSetColumnIndex(++column);
        ImGui::Text("%lu", i);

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
