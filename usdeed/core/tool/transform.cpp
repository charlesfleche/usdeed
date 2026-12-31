// The default check level of cppcheck does not follow all the branches of this
// file. It reports this as a finding, which fails tools/check.sh.
// cppcheck-suppress-file normalCheckLevelMaxBranches
// The Transform tool: the user moves, rotates, and scales the selected prims
// with a gizmo. It edits with the action Transform only, so one drag is one
// undo entry.

#include "usdeed/core/action/transform.h"
#include "usdeed/core/action/types.h"
#include "usdeed/core/context/action.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/core/context/viewport.h"
#include "usdeed/core/panel/layout.h"
#include "usdeed/core/panel/numbers.h"
#include "usdeed/core/tool/gizmo.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/tool/base.h>
#include <usdeed/base/tool/registry.h>

#include <pxr/base/gf/vec2d.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>

#include <imgui.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

[[nodiscard]] std::optional<Gizmo>
GizmoOf(const std::optional<TransformTarget> &target,
        const ViewportState &viewport) {
  return target ? MakeGizmo(target->center, target->axes, viewport.GetCamera(),
                            viewport.GetSize())
                : std::nullopt;
}

} // namespace

class TransformTool final : public ToolBase {
public:
  void Update(Context &ctx) override;

private:
  // From the press on a handle to the release.
  struct Drag final {
    // As at the press: the drag is measured from there.
    Gizmo gizmo;
    Handle handle;
    PXR_NS::GfVec2d press;
    // The `move`, `rotate`, or `scale` of the action, so far.
    PXR_NS::GfVec3d value{0.0};
    // Of a ring: the degrees that the mouse turned, and where it was then.
    double turned = 0.0;
    PXR_NS::GfVec2d last{0.0};
    // The active action that this drag runs. Null before the first real move:
    // a press alone edits nothing.
    const ActionBase *action = nullptr;
  };

  // Runs the action for the position of the mouse. True when it ran.
  bool Move(Context &ctx);
  void End(Context &ctx);
  // The active action, when it is the one that `drag` runs. Else null.
  [[nodiscard]] static const ActionState::ActiveAction *
  ActiveOf(ActionState &actions, const Drag &drag);
  void DrawPanel(const std::optional<TransformTarget> &target) const;

  std::optional<Drag> _drag;
  // Why the last drag was refused, and the prims that it was for.
  std::string _message;
  PXR_NS::SdfPathVector _refused;
};

void TransformTool::Update(Context &ctx) {
  auto &viewport = ctx.Get<ViewportState>();
  const auto &mouse = viewport.GetMouse();
  const auto stage = GetValidStage(ctx);
  auto target = ReadTransformTarget(stage);
  auto gizmo = GizmoOf(target, viewport);

  std::optional<Handle> lit;
  if (_drag) {
    lit = _drag->handle;
  } else if (gizmo && ImGui::IsMousePosValid() &&
             !ImGui::GetIO().WantCaptureMouse) {
    lit = HandleAt(*gizmo, mouse.position);
  }
  // A press outside of the handles is not used: it selects.
  if (mouse.pressed && gizmo && lit) {
    viewport.UsePress();
    _drag = Drag{.gizmo = *gizmo,
                 .handle = *lit,
                 .press = mouse.position,
                 .value = GfVec3d(IsScale(*lit) ? 1.0 : 0.0),
                 .last = mouse.position};
    _message.clear();
  }

  bool edited = false;
  if (_drag) {
    // The frame of the release can also hold the last move.
    if (mouse.held || mouse.released) {
      _refused = target ? target->prims : SdfPathVector{};
      edited = Move(ctx);
    }
    if (!mouse.held) {
      End(ctx);
    } else if (_drag) {
      viewport.SetDragging();
    }
  }
  if (edited) {
    target = ReadTransformTarget(stage);
    gizmo = GizmoOf(target, viewport);
  }

  // Hydra draws it over the scene. It is made of prims for Hydra only, in no
  // stage. All the meshes of the viewport are the ones of this tool.
  if (gizmo) {
    // The boxes of the scale handles follow the mouse during their drag.
    DrawGizmo(viewport, *gizmo, lit,
              _drag && IsScale(_drag->handle) ? _drag->value : GfVec3d(1.0));
  } else {
    viewport.ClearMeshes();
  }
  DrawPanel(target);
}

bool TransformTool::Move(Context &ctx) {
  const auto &viewport = ctx.Get<ViewportState>();
  const auto &position = viewport.GetMouse().position;
  // Update() calls it only during a drag.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  Drag &drag = *_drag;
  // A click that shakes is not a drag, as for the selection. The threshold of
  // ImGui is in the unit of the window, which can differ from the pixels of
  // the image.
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  const GfVec2d moved = GfCompMult(position - drag.press,
                                   GfVec2d(static_cast<double>(display.x),
                                           static_cast<double>(display.y))) /
                        2.0;
  if (drag.action == nullptr &&
      moved.GetLength() <
          static_cast<double>(ImGui::GetIO().MouseDragThreshold)) {
    return false;
  }
  std::optional<GfVec3d> value;
  TfToken parameter;
  if (IsRotation(drag.handle)) {
    // Step by step, to count the turns.
    drag.turned += DragTurn(drag.gizmo, drag.handle, drag.last, position);
    drag.last = position;
    value = DragRotate(drag.gizmo, drag.handle, drag.turned);
    parameter = TransformTokens->rotate;
  } else if (IsScale(drag.handle)) {
    value = DragScale(drag.gizmo, drag.handle, drag.press, position);
    parameter = TransformTokens->scale;
  } else {
    value = DragMove(drag.gizmo, drag.handle, drag.press, position);
    parameter = TransformTokens->move;
  }
  // A mouse that does not move changes nothing: no need to run again.
  if (!value || (drag.action != nullptr && *value == drag.value)) {
    return false;
  }

  auto &actions = ctx.Get<ActionState>();
  ActionResult result{.status = ActionStatus::Cancelled};
  if (drag.action == nullptr) {
    auto action = ActionRegistry::CreateAction(ActionTypeTokens->transform);
    action->SetParameter(parameter, VtValue(*value));
    drag.action = action.get();
    result = actions.Run(std::move(action));
  } else if (const auto *active = ActiveOf(actions, drag)) {
    active->action->SetParameter(parameter, VtValue(*value));
    result = actions.RunActiveAction();
  }
  drag.value = *value;
  _message = result.message;
  // Refused, or an edit from outside released the action: the drag is over. A
  // new action would move the prims once more.
  if (ActiveOf(actions, drag) == nullptr) {
    _drag.reset();
  }
  return true;
}

const ActionState::ActiveAction *TransformTool::ActiveOf(ActionState &actions,
                                                         const Drag &drag) {
  const ActionState::ActiveAction *active = actions.GetActive();
  return active != nullptr && active->action.get() == drag.action ? active
                                                                  : nullptr;
}

void TransformTool::End(Context &ctx) {
  auto &actions = ctx.Get<ActionState>();
  if (_drag) {
    if (ActiveOf(actions, *_drag) != nullptr) {
      actions.Release();
    }
    _drag.reset();
  }
}

// Read only. Its place is the one of the panel of Measure: only one tool is
// active.
void TransformTool::DrawPanel(
    const std::optional<TransformTarget> &target) const {
  constexpr PanelRect DefaultRect{
      .left = 0.25F, .top = 0.05F, .width = 0.25F, .height = 0.2F};
  SetNextWindowDefaultRect(DefaultRect);
  if (ImGui::Begin("Transform", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    if (!target) {
      Text("Select a prim to move, rotate, or scale it.");
    } else {
      if (target->prims.size() == 1) {
        Text("Translation: " + NumbersText(target->translate));
        Text("Rotation: " + NumbersText(target->rotate));
        Text("Scale: " + NumbersText(target->scale));
      } else {
        // A move and a rotation are on the axes of the world. A scale is on the
        // axes of each prim.
        const char *label = "Move: ";
        if (_drag && IsRotation(_drag->handle)) {
          label = "Rotate: ";
        } else if (_drag && IsScale(_drag->handle)) {
          label = "Scale: ";
        }
        Text(label + NumbersText(_drag ? _drag->value : GfVec3d(0.0)));
      }
      if (!_message.empty() && _refused == target->prims) {
        // In heights of the font.
        constexpr float WrapWidth = 20.0F;
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * WrapWidth);
        Text(_message);
        ImGui::PopTextWrapPos();
      }
    }
  }
  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_TOOL(ED_NS::TransformTool)
