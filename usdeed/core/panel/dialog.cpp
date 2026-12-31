// The default check level of cppcheck does not follow all the branches of this
// file. It reports this as a finding, which fails tools/check.sh.
// cppcheck-suppress-file normalCheckLevelMaxBranches

#include "usdeed/core/context/action.h"
#include "usdeed/core/context/viewport.h"
#include "usdeed/core/panel/layout.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/base/gf/vec3d.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <optional>
#include <string>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

constexpr float DragSpeed = 0.1F;

// `number` inside the hard limits.
template <typename T>
[[nodiscard]] T Clamped(const Parameter &parameter, T number) {
  const Limits &hard = parameter.GetHardLimits();
  if (hard.min) {
    number = std::max(number, static_cast<T>(*hard.min));
  }
  if (hard.max) {
    number = std::min(number, static_cast<T>(*hard.max));
  }
  return number;
}

// What the widget of a parameter shows: its value, or for an empty one the zero
// of its type. Empty when the value is, and the type has no widget.
[[nodiscard]] VtValue Shown(const Parameter &parameter) {
  if (!parameter.GetValue().IsEmpty()) {
    return parameter.GetValue();
  }
  const TfType &type = parameter.GetType();
  if (type == TfType::Find<bool>()) {
    return VtValue(false);
  }
  if (type == TfType::Find<int>()) {
    return VtValue(Clamped(parameter, 0));
  }
  if (type == TfType::Find<double>()) {
    return VtValue(Clamped(parameter, 0.0));
  }
  if (type == TfType::Find<std::string>()) {
    return VtValue(std::string());
  }
  if (type == TfType::Find<GfVec3d>()) {
    return VtValue(GfVec3d(0.0));
  }
  return {};
}

// A slider over the soft limits, or else a field to drag. Ctrl+click types a
// value, which can be outside of the soft limits.
template <typename T>
[[nodiscard]] bool NumberWidget(const Parameter &parameter, ImGuiDataType type,
                                float speed, VtValue &value) {
  const char *label = parameter.GetText().c_str();
  T number = value.UncheckedGet<T>();
  bool changed = false;
  const Limits &soft = parameter.GetSoftLimits();
  if (soft.min && soft.max) {
    const T low = static_cast<T>(*soft.min);
    const T high = static_cast<T>(*soft.max);
    changed = ImGui::SliderScalar(label, type, &number, &low, &high);
  } else {
    changed = ImGui::DragScalar(label, type, &number, speed);
  }
  if (!changed) {
    return false;
  }
  value = VtValue(Clamped(parameter, number));
  return true;
}

// The widget of one parameter, by the type of its value. True when the user
// changed `value`, which is Shown(). Nothing when the type has no widget.
[[nodiscard]] std::optional<bool> Widget(const Parameter &parameter,
                                         VtValue &value) {
  const char *label = parameter.GetText().c_str();
  if (value.IsHolding<bool>()) {
    bool checked = value.UncheckedGet<bool>();
    const bool changed = ImGui::Checkbox(label, &checked);
    value = VtValue(checked);
    return changed;
  }
  if (value.IsHolding<int>()) {
    return NumberWidget<int>(parameter, ImGuiDataType_S32, 1.0F, value);
  }
  if (value.IsHolding<double>()) {
    return NumberWidget<double>(parameter, ImGuiDataType_Double, DragSpeed,
                                value);
  }
  if (value.IsHolding<std::string>()) {
    auto text = value.UncheckedGet<std::string>();
    const bool changed = ImGui::InputText(label, &text);
    value = VtValue(text);
    return changed;
  }
  if (value.IsHolding<GfVec3d>()) {
    auto vector = value.UncheckedGet<GfVec3d>();
    const bool changed = ImGui::DragScalarN(label, ImGuiDataType_Double,
                                            vector.data(), 3, DragSpeed);
    value = VtValue(vector);
    return changed;
  }
  ImGui::TextUnformatted(
      (parameter.GetText() + ": no widget for this type").c_str());
  return std::nullopt;
}

// The parameters of the active action. An adjustable one executes again at each
// change, and one that needs input when the user says so.
void DrawActive(ActionState &actions, const ActionState::ActiveAction &active) {
  ActionBase &action = *active.action;
  if (!active.message.empty()) {
    ImGui::PushTextWrapPos();
    ImGui::TextUnformatted(active.message.c_str());
    ImGui::PopTextWrapPos();
  }
  bool changed = false;
  for (const Parameter &parameter : action.GetParameters()) {
    VtValue value = Shown(parameter);
    if (Widget(parameter, value).value_or(false)) {
      action.SetParameter(parameter.GetName(), value);
      changed = true;
    }
  }
  bool execute = changed;
  if (active.lastExecutionStatus == ActionStatus::NeedsInput) {
    execute = ImGui::Button("Run");
    if (execute) {
      // The values as the panel shows them: also the ones that the user did not
      // change. Without a widget, there is none.
      for (const Parameter &parameter : action.GetParameters()) {
        if (parameter.GetValue().IsEmpty()) {
          action.SetParameter(parameter.GetName(), Shown(parameter));
        }
      }
    } else if (ImGui::Button("Cancel")) {
      actions.Release();
    }
  }
  // After all the widgets: it can release the action. It reports a failure
  // itself.
  if (execute) {
    static_cast<void>(actions.RunActiveAction());
  }
}

} // namespace

// The dialog of the parameters of an action. It does not block the others.
class ActionDialog final : public PanelBase {
public:
  void Draw(Context &ctx) override;
};

void ActionDialog::Draw(Context &ctx) {
  auto &actions = ctx.Get<ActionState>();
  const ActionState::ActiveAction *active = actions.GetActive();
  // While a tool drags, its action is the active one: no panel for it.
  if (active == nullptr || ctx.Get<ViewportState>().IsDragging()) {
    return;
  }

  constexpr PanelRect DefaultRect{
      .left = 0.3F, .top = 0.35F, .width = 0.35F, .height = 0.3F};
  SetNextWindowDefaultRect(DefaultRect);
  // The same window for all the actions: the text before ### is only shown.
  const std::string title = active->label + "###Parameters";
  bool open = true;
  if (ImGui::Begin(title.c_str(), &open)) {
    DrawActive(actions, *active);
  }
  ImGui::End();
  if (!open) {
    actions.Release();
  }
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::ActionDialog)
