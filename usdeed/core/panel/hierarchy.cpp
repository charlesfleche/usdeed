#include "usdeed/core/context/selection.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/core/panel/layout.h"

#include "usdeed/ed.h"
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/pxr.h>
#include <pxr/usd/usd/prim.h>
// TraverseAll returns a UsdPrimRange by value: misc-include-cleaner does not
// see this use.
#include <pxr/usd/usd/primRange.h> // IWYU pragma: keep

#include <imgui.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class HierarchyPanel final : public PanelBase {
public:
  void Draw(Context &ctx) override;
};

// PERF: walk through the scene for only what is displayed
// not the full hierarchy
void HierarchyPanel::Draw(Context &ctx) {
  constexpr PanelRect DefaultRect{
      .left = 0.0F, .top = 0.0F, .width = 0.25F, .height = 0.7F};
  SetNextWindowDefaultRect(DefaultRect);
  ImGui::Begin("Hierarchy");

  if (ImGui::BeginTable("Hierarchy", 3)) {
    const auto &query = ctx.Get<SelectionState>().GetMembershipQuery();

    for (const auto &prim : GetValidStage(ctx)->TraverseAll()) {
      // The editor keeps the selection there: it is not a prim of the user.
      if (prim.GetPath() == StageState::GetSelectionPrimPath()) {
        continue;
      }
      ImGui::TableNextRow();

      const bool selected =
          static_cast<bool>(query.IsPathIncluded(prim.GetPath()));
      ImGui::TableNextColumn();
      ImGui::Selectable(prim.GetPath().GetText(), selected,
                        ImGuiSelectableFlags_SpanAllColumns);

      ImGui::TableNextColumn();
      ImGui::TextUnformatted(prim.GetTypeName().GetText());

      ImGui::TableNextColumn();
      ImGui::TextUnformatted(prim.IsActive() ? "Active" : "Inactive");
    }
    ImGui::EndTable();
  }

  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::HierarchyPanel)
