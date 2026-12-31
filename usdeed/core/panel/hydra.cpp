#include "usdeed/core/context/selection.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/core/context/tool.h"
#include "usdeed/core/context/ui.h"
#include "usdeed/core/context/viewport.h"
#include "usdeed/core/panel/overlay.h"
#include "usdeed/core/panel/select.h"
#include "usdeed/ed.h"

#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/prim.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/panel/base.h>
#include <usdeed/base/panel/type.h>

#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/vec2d.h>
#include <pxr/base/gf/vec4d.h>
#include <pxr/base/gf/vec4f.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/imaging/hd/sceneDelegate.h>
#include <pxr/imaging/hdx/pickTask.h>
#include <pxr/pxr.h>
#include <pxr/usdImaging/usdImagingGL/engine.h>
#include <pxr/usdImaging/usdImagingGL/renderParams.h>

#include <imgui.h>

#include <cstdint>
#include <memory>
#include <optional>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

// The left button was released over the viewport, where it was pressed, without
// a drag.
[[nodiscard]] bool ViewportClicked() {
  const ImGuiIO &input = ImGui::GetIO();
  // ImGui does not update the drag distance in the frame of the release, which
  // the last move of a fast drag can share.
  const ImVec2 moved(
      input.MousePos.x - input.MouseClickedPos[ImGuiMouseButton_Left].x,
      input.MousePos.y - input.MouseClickedPos[ImGuiMouseButton_Left].y);
  const float threshold = input.MouseDragThreshold * input.MouseDragThreshold;
  return ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
         !input.MouseDownOwned[ImGuiMouseButton_Left] &&
         !input.WantCaptureMouse &&
         input.MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] < threshold &&
         (moved.x * moved.x) + (moved.y * moved.y) < threshold;
}

[[nodiscard]] GfVec2d ImVec2ToGf(const ImVec2 &vec) {
  return {static_cast<double>(vec.x), static_cast<double>(vec.y)};
}

// The left button over the viewport. ImGui comes first: a press on a panel is
// not for the viewport. Outside of the window, ImGui has no position of the
// mouse: it stays at `last`.
[[nodiscard]] ViewportMouse ReadMouse(const GfVec2d &last) {
  const ImGuiIO &input = ImGui::GetIO();
  // The mouse and the display have the unit of the window, which can differ
  // from the pixels of the framebuffer. Both become -1 to 1, with y up.
  const GfVec2d mouse(ImVec2ToGf(input.MousePos));
  const GfVec2d display(ImVec2ToGf(input.DisplaySize));
  // False from the frame of a press on a panel.
  const bool ours = !input.MouseDownOwned[ImGuiMouseButton_Left];
  return {
      .position = ImGui::IsMousePosValid()
                      ? GfVec2d((2 * mouse[0] / display[0]) - 1.0,
                                1.0 - (2 * mouse[1] / display[1]))
                      : last,
      .pressed = ours && !input.WantCaptureMouse &&
                 ImGui::IsMouseClicked(ImGuiMouseButton_Left),
      .held = ours && ImGui::IsMouseDown(ImGuiMouseButton_Left),
      .released = ours && ImGui::IsMouseReleased(ImGuiMouseButton_Left),
  };
}

} // namespace

class HydraPanel final : public PanelBase {
public:
  HydraPanel();
  ~HydraPanel() override = default;

  void Draw(Context &ctx) override;

private:
  ED_DISABLE_COPY_AND_ASSIGN(HydraPanel);

  [[nodiscard]] UsdImagingGLEngine &GetEngine(const Context &ctx);

  // The prim of the scene under the mouse, or nothing. `camera` is the one of
  // the last draw.
  [[nodiscard]] std::optional<SceneHit> Pick(Context &ctx,
                                             const GfFrustum &camera);

  std::unique_ptr<UsdImagingGLEngine> _engine;
  UsdImagingGLRenderParams _params;
  ToolOverlay _overlay;
  GfMatrix4d _view{1.0};
  uint64_t _lastContextId = 0;
};

HydraPanel::HydraPanel() {
  _params.frame = UsdTimeCode::Default();
  _params.drawMode = UsdImagingGLDrawMode::DRAW_SHADED_SMOOTH;
  _params.enableLighting = false;
  const GfVec4f clearColor(0.1F, 0.1F, 0.1F, 1.0F);
  _params.clearColor = clearColor;
  _params.highlight = true;

  const GfVec3d eye(5.0, 5.0, 5.0);
  _view.SetLookAt(eye, GfVec3d(0.0, 0.0, 0.0), GfVec3d(0.0, 1.0, 0.0));
}

void HydraPanel::Draw(Context &ctx) {
  const auto &paths = ctx.Get<SelectionState>().GetIncludedPathSet();

  auto &engine = GetEngine(ctx);

  engine.SetSelected(SdfPathVector(paths.cbegin(), paths.cend()));

  const double fov = 45.0;
  const double nearClip = 0.1;
  const double farClip = 1000.0;

  const auto &state = ctx.Get<UiState>();
  const auto &size = state.GetFramebufferSize();
  auto &viewport = ctx.Get<ViewportState>();
  auto &tools = ctx.Get<ToolState>();
  // A minimized window can have an empty framebuffer: no aspect ratio.
  if (size[0] <= 0 || size[1] <= 0) {
    viewport.SetMouse({});
    tools.Update();
    return;
  }

  GfFrustum camera;
  camera.SetPerspective(fov, state.GetFramebufferAspectRatio(), nearClip,
                        farClip);
  camera.SetPositionAndRotationFromMatrix(_view.GetInverse());

  engine.SetRenderViewport(GfVec4d(0, 0, size[0], size[1]));
  engine.SetCameraState(_view, camera.ComputeProjectionMatrix());
  engine.Render(ctx.Get<StageState>().GetStage()->GetPseudoRoot(), _params);

  // The order: the scene, then the tool, which sees the mouse and can use the
  // press, then its meshes over the scene, then the selection.
  viewport.SetCamera(camera, size);
  viewport.SetMouse(ReadMouse(viewport.GetMouse().position));
  viewport.SetScenePick([this, &ctx, camera] { return Pick(ctx, camera); });
  tools.Update();
  _overlay.Draw(viewport);

  // A pick renders the scene again: only for a click.
  if (ViewportClicked() && !viewport.IsPressUsed()) {
    const auto hit = Pick(ctx, camera);
    SelectClicked(ctx, hit ? hit->path : SdfPath());
  }
}

std::optional<SceneHit> HydraPanel::Pick(Context &ctx,
                                         const GfFrustum &camera) {
  const GfVec2d position = ctx.Get<ViewportState>().GetMouse().position;
  // The part of the camera that sees one pixel.
  const auto &size = ctx.Get<UiState>().GetFramebufferSize();
  const GfFrustum pixel = camera.ComputeNarrowedFrustum(
      position, GfVec2d(1.0 / size[0], 1.0 / size[1]));

  UsdImagingGLEngine::IntersectionResultVector results;
  if (!GetEngine(ctx).TestIntersection(
          {.resolveMode = HdxPickTokens->resolveNearestToCenter},
          pixel.ComputeViewMatrix(), pixel.ComputeProjectionMatrix(),
          ctx.Get<StageState>().GetStage()->GetPseudoRoot(), _params,
          &results)) {
    return std::nullopt;
  }
  // The instancer for one of its instances, not a prototype.
  const auto &hit = results.front();
  UsdPrim prim = ctx.Get<StageState>().GetStage()->GetPrimAtPath(
      hit.instancerContext.empty() ? hit.hitPrimPath
                                   : hit.instancerContext.front().first);
  // A native instance, not a prim in it, which the hierarchy does not show and
  // no action can edit.
  while (prim.IsInstanceProxy()) {
    prim = prim.GetParent();
  }
  return SceneHit{.path = prim.GetPath(), .point = hit.hitPoint};
}

UsdImagingGLEngine &HydraPanel::GetEngine(const Context &ctx) {
  // Brute forcing engine recreation for now, we can probably be
  // way finer than that
  if (_lastContextId != ctx.GetId()) {
    _engine = std::make_unique<UsdImagingGLEngine>();

    _lastContextId = ctx.GetId();
  }

  TF_AXIOM(_engine);
  return *_engine;
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_PANEL(ED_NS::HydraPanel)
