// The Measure tool: the user draws a line in the viewport, and reads its length
// and its angles. It edits nothing, so there is no undo entry.

#include "usdeed/core/context/stage.h"
#include "usdeed/core/context/viewport.h"
#include "usdeed/core/panel/layout.h"
#include "usdeed/core/panel/numbers.h"
#include "usdeed/core/tool/measurement.h"

#include "usdeed/ed.h"
#include <usdeed/base/context/context.h>
#include <usdeed/base/tool/base.h>
#include <usdeed/base/tool/registry.h>

#include <pxr/base/gf/math.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usdGeom/metrics.h>
#include <pxr/usd/usdGeom/tokens.h>

#include <imgui.h>

#include <optional>
#include <string>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class MeasureTool final : public ToolBase {
public:
  void Update(Context &ctx) override;

private:
  struct Line final {
    GfVec3d first;
    GfVec3d second;
  };

  void DrawPanel(Context &ctx) const;

  // Nothing before the first press. The tool is destroyed when it stops, and
  // the line with it.
  std::optional<Line> _line;
};

void MeasureTool::Update(Context &ctx) {
  auto &viewport = ctx.Get<ViewportState>();
  const auto &mouse = viewport.GetMouse();
  if (mouse.pressed) {
    // A click never selects with this tool.
    viewport.UsePress();
    const GfVec3d point = PointUnderMouse(viewport, GfVec3d(0.0));
    _line = Line{.first = point, .second = point};
  } else if (_line && (mouse.held || mouse.released)) {
    _line->second = PointUnderMouse(viewport, _line->first);
  }

  if (_line) {
    // Hydra draws it, over the scene. It is a prim for Hydra only, in no
    // stage. The same data as in the frame before costs nothing.
    viewport.SetMesh(SdfPath("/Measure/Line"),
                     LineMesh(_line->first, _line->second, viewport.GetCamera(),
                              viewport.GetSize()[1]));
  }
  DrawPanel(ctx);
}

void MeasureTool::DrawPanel(Context &ctx) const {
  // At the top left of the viewport. Its size follows its text.
  constexpr PanelRect DefaultRect{
      .left = 0.25F, .top = 0.05F, .width = 0.25F, .height = 0.25F};
  SetNextWindowDefaultRect(DefaultRect);
  if (ImGui::Begin("Measure", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    if (!_line) {
      Text("Drag in the viewport to draw a line.");
    } else {
      const auto stage = GetValidStage(ctx);
      const GfVec3d line = _line->second - _line->first;
      Text("First point: " + NumbersText(_line->first));
      Text("Second point: " + NumbersText(_line->second));
      Text("Distance: " + DistanceText(line.GetLength(), stage));
      const auto rotation =
          RotationFromX(line, UsdGeomGetStageUpAxis(stage) == UsdGeomTokens->z
                                  ? GfVec3d::ZAxis()
                                  : GfVec3d::YAxis());
      if (!rotation) {
        Text("Rotation: none, the line has no length");
      } else {
        ImGui::SeparatorText("Rotation from +X");
        const GfVec3d &degrees = rotation->degrees;
        Text("Degrees (X Y Z): " + NumbersText(degrees));
        Text("Radians (X Y Z): " +
             NumbersText({GfDegreesToRadians(degrees[0]),
                          GfDegreesToRadians(degrees[1]),
                          GfDegreesToRadians(degrees[2])}));
        const GfVec3d &imaginary = rotation->quat.GetImaginary();
        Text("Quaternion (W X Y Z): " +
             NumbersText({rotation->quat.GetReal(), imaginary[0], imaginary[1],
                          imaginary[2]}));
      }
    }
  }
  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_TOOL(ED_NS::MeasureTool)
