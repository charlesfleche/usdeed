// The default check level of cppcheck does not follow all the branches of this
// file. It reports this as a finding, which fails tools/check.sh.
// cppcheck-suppress-file normalCheckLevelMaxBranches

#include "usdeed/core/context/dialog.h"
#include "usdeed/core/context/action.h"
#include "usdeed/core/panel/layout.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/base/gf/vec3d.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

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

// The types that Widget() has a widget for.
[[nodiscard]] bool HasWidget(const Parameter &parameter) {
  const VtValue value = Shown(parameter);
  return value.IsHolding<bool>() || value.IsHolding<int>() ||
         value.IsHolding<double>() || value.IsHolding<std::string>() ||
         value.IsHolding<GfVec3d>();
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

// What an action asks before its run: its question, and its required values.
void DrawRequest(DialogState &dialog, DialogState::Request &request) {
  if (!request.question.empty()) {
    ImGui::PushTextWrapPos();
    ImGui::TextUnformatted(request.question.c_str());
    ImGui::PopTextWrapPos();
  }
  for (const TfToken &name : request.missing) {
    const Parameter &parameter = *request.action->FindParameter(name);
    VtValue value = Shown(parameter);
    // "Run" gives the values as the panel shows them: also the ones that the
    // user did not change. Without a widget, the user cannot give one: no
    // default for it, and Run() says that it needs a value.
    const auto changed = Widget(parameter, value);
    if (changed && (*changed || parameter.GetValue().IsEmpty())) {
      request.action->SetParameter(name, value);
    }
  }
  if (ImGui::Button("Run")) {
    dialog.Accept();
  } else if (ImGui::Button("Cancel")) {
    dialog.Close();
  }
}

// The parameters of the last run: each change updates it.
void DrawRun(ActionState &actions, const ActionState::RunInfo &run) {
  // A copy: an update can replace the action of the run.
  const std::vector<Parameter> parameters = run.action->GetParameters();
  for (const Parameter &parameter : parameters) {
    // The value of the run at each frame: it stays after a failed update.
    VtValue value = Shown(parameter);
    if (Widget(parameter, value).value_or(false)) {
      // Update() reports a failure itself.
      static_cast<void>(actions.Update({{parameter.GetName(), value}}));
    }
  }
}

} // namespace

// The dialog of the parameters of an action. It does not block the others.
class DialogPanel final : public PanelBase {
public:
  void Draw(Context &ctx) override;
};

void DialogPanel::Draw(Context &ctx) {
  auto &dialog = ctx.Get<DialogState>();
  DialogState::Request *request = dialog.GetRequest();
  const ActionState::RunInfo *run = dialog.GetRun();
  // A run without a widget has nothing to change: no window.
  if (request == nullptr &&
      (run == nullptr || std::ranges::none_of(run->action->GetParameters(),
                                              [](const Parameter &parameter) {
                                                return HasWidget(parameter);
                                              }))) {
    return;
  }

  constexpr PanelRect DefaultRect{
      .left = 0.3F, .top = 0.35F, .width = 0.35F, .height = 0.3F};
  SetNextWindowDefaultRect(DefaultRect);
  // The same window for all the actions: the text before ### is only shown.
  const std::string title =
      (request != nullptr ? request->label : run->label) + "###Parameters";
  bool open = true;
  if (ImGui::Begin(title.c_str(), &open)) {
    if (request != nullptr) {
      DrawRequest(dialog, *request);
    } else {
      DrawRun(ctx.Get<ActionState>(), *run);
    }
  }
  ImGui::End();
  if (!open) {
    dialog.Close();
  }
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::DialogPanel)
