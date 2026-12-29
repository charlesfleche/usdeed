#include "usdeed/core/action/activate.h"
#include "usdeed/core/context/action.h"
#include "usdeed/core/context/selection.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/core/panel/layout.h"
#include "usdeed/core/panel/select.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/usd/prim.h>
// TraverseAll returns a UsdPrimRange by value: misc-include-cleaner does not
// see this use.
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/primRange.h> // IWYU pragma: keep

#include <imgui.h>

#include <utility>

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
  // Selected after the loop: the action edits the stage that the loop reads.
  SdfPath clicked;
  SdfPath toggled;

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
      if (ImGui::Selectable(prim.GetPath().GetText(), selected,
                            ImGuiSelectableFlags_SpanAllColumns |
                                ImGuiSelectableFlags_AllowOverlap)) {
        clicked = prim.GetPath();
      }

      ImGui::TableNextColumn();
      ImGui::TextUnformatted(prim.GetTypeName().GetText());

      ImGui::TableNextColumn();
      ImGui::PushID(prim.GetPath().GetText());
      bool active = prim.IsActive();
      if (ImGui::Checkbox("##active", &active)) {
        toggled = prim.GetPath();
      }
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
  if (!clicked.IsEmpty()) {
    SelectClicked(ctx, clicked);
  }
  // Not with the button of the action: CanExecute() is for the selection, and
  // this is the prim of the row, selected or not.
  if (!toggled.IsEmpty()) {
    // Run() reports a failure itself.
    auto activate =
        ActionRegistry::CreateAction(TfType::FindByName("ed::ActivateAction"));
    activate->SetParameter(ActivateTokens->paths,
                           VtValue(SdfPathVector{toggled}));
    activate->SetParameter(ActivateTokens->operation,
                           VtValue(ActivateOperation::Toggle));
    static_cast<void>(ctx.Get<ActionState>().Run(std::move(activate)));
  }

  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::HierarchyPanel)
