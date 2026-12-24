#include "usdeed/core/context/selection.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/core/panel/layout.h"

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
  SetNextWindowDefaultRect(0.0f, 0.0f, 0.25f, 0.7f);
  ImGui::Begin("Hierarchy");

  if (ImGui::BeginTable("Hierarchy", 3)) {
    const auto &query = ctx.Get<SelectionState>().GetMembershipQuery();

    for (const auto &prim : GetValidStage(ctx)->TraverseAll()) {
      ImGui::TableNextRow();

      bool selected = query.IsPathIncluded(prim.GetPath());
      ImGui::TableNextColumn();
      ImGui::Selectable(prim.GetPath().GetText(), selected,
                        ImGuiSelectableFlags_SpanAllColumns);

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
