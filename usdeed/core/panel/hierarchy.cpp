// #include "usdeed/core/command/select.h"
// #include "usdeed/core/context/command.h"
#include "usdeed/core/context/selection.h"
#include "usdeed/core/context/stage.h"

#include <usdeed/base/command/registry.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/primRange.h>

#include <imgui.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class HierarchyPanel : public PanelBase {
public:
  void Draw(Context &) override;
};

// PERF: walk through the scene for only what is displayed
// not the full hierarchy
void HierarchyPanel::Draw(Context &ctx) {
  ImGui::Begin("Hierarchy");

  if (ImGui::BeginTable("Hierarchy", 3)) {
    const auto &query = ctx.Get<SelectionState>().GetMembershipQuery();

    for (const auto &prim : GetValidStage(ctx)->TraverseAll()) {
      ImGui::TableNextRow();

      bool selected = query.IsPathIncluded(prim.GetPath());
      ImGui::TableNextColumn();
      if (ImGui::Selectable(prim.GetPath().GetText(), selected,
                            ImGuiSelectableFlags_SpanAllColumns)) {
        // auto command = CreateNewCommand<SelectCommand>();
        // TF_AXIOM(command);
        // command->SetPrim(prim);
        // command->SetAction(selected ? SelectCommand::Action::Deselect
        //                             : SelectCommand::Action::Select);
        // ExecuteCommand(ctx, std::move(command));
      }

      ImGui::TableNextColumn();
      ImGui::Text("%s", prim.GetTypeName().GetText());

      ImGui::TableNextColumn();
      ImGui::Text("%s", prim.IsActive() ? "Active" : "Inactive");
    }
    ImGui::EndTable();
  }

  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::HierarchyPanel)
