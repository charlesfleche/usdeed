// What the Measure tool computes: the point under the mouse, the distance and
// its unit, the rotation, and the mesh of the line. No window.

#include "usdeed/core/context/viewport.h"
#include "usdeed/core/panel/numbers.h"
#include "usdeed/core/tool/measurement.h"
#include "usdeed/ed.h"
#include <usdeed/base/context/context.h>

#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/math.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/rotation.h>
#include <pxr/base/gf/vec2d.h>
#include <pxr/base/gf/vec2i.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usdGeom/metrics.h>

#include <cmath>
#include <cstddef>
#include <optional>

PXR_NAMESPACE_USING_DIRECTIVE

// The numbers are the values of the tests.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

[[nodiscard]] bool Close(const GfVec3d &first, const GfVec3d &second) {
  return GfIsClose(first, second, 1e-6);
}

void TestPlane() {
  ED_NS::Context ctx;
  auto &viewport = ctx.Get<ED_NS::ViewportState>();
  // From z = 5, along -z: at z = 0, the image goes from -5 to 5.
  GfFrustum camera;
  camera.SetPerspective(90.0, 1.0, 1.0, 100.0);
  camera.SetPosition(GfVec3d(0, 0, 5));
  viewport.SetCamera(camera, GfVec2i(100, 100));
  viewport.SetMouse({.position = GfVec2d(1, 0)});

  // Through the origin for a first point, and through the first point for the
  // second: the plane faces the camera, so only the depth counts.
  TF_AXIOM(
      Close(ED_NS::PointUnderMouse(viewport, GfVec3d(0.0)), GfVec3d(5, 0, 0)));
  TF_AXIOM(Close(ED_NS::PointUnderMouse(viewport, GfVec3d(7, 8, -5)),
                 GfVec3d(10, 0, -5)));

  // A surface comes before the plane.
  viewport.SetScenePick([] {
    return std::optional<ED_NS::SceneHit>(
        ED_NS::SceneHit{.path = SdfPath("/Hit"), .point = GfVec3d(1, 2, 3)});
  });
  TF_AXIOM(ED_NS::PointUnderMouse(viewport, GfVec3d(0.0)) == GfVec3d(1, 2, 3));
}

// The rotation turns +X to the line, and the angles give it back.
[[nodiscard]] ED_NS::LineRotation Checked(const GfVec3d &line,
                                          const GfVec3d &upAxis) {
  const auto found = ED_NS::RotationFromX(line, upAxis);
  TF_AXIOM(found);
  const GfRotation fromQuat(found.value_or(ED_NS::LineRotation{}).quat);
  TF_AXIOM(
      Close(fromQuat.TransformDir(GfVec3d::XAxis()), line.GetNormalized()));
  // X first: with Gf, the left one of a product applies first.
  const GfRotation fromAngles =
      GfRotation(GfVec3d::XAxis(),
                 found.value_or(ED_NS::LineRotation{}).degrees[0]) *
      GfRotation(GfVec3d::YAxis(),
                 found.value_or(ED_NS::LineRotation{}).degrees[1]) *
      GfRotation(GfVec3d::ZAxis(),
                 found.value_or(ED_NS::LineRotation{}).degrees[2]);
  for (const auto &axis :
       {GfVec3d::XAxis(), GfVec3d::YAxis(), GfVec3d::ZAxis()}) {
    TF_AXIOM(Close(fromAngles.TransformDir(axis), fromQuat.TransformDir(axis)));
  }
  return found.value_or(ED_NS::LineRotation{});
}

void TestRotation() {
  const GfVec3d yUp = GfVec3d::YAxis();
  const GfVec3d zUp = GfVec3d::ZAxis();
  TF_AXIOM(!ED_NS::RotationFromX(GfVec3d(0.0), yUp));

  TF_AXIOM(Close(Checked(GfVec3d(2, 0, 0), yUp).degrees, GfVec3d(0.0)));
  TF_AXIOM(Close(Checked(GfVec3d(1, 1, 0), yUp).degrees, GfVec3d(0, 0, 45)));
  // On the ground of a Y-up stage, only a Y angle, also past a quarter turn.
  TF_AXIOM(Close(Checked(GfVec3d(1, 0, -1), yUp).degrees, GfVec3d(0, 45, 0)));
  TF_AXIOM(Close(Checked(GfVec3d(-1, 0, -1), yUp).degrees, GfVec3d(0, 135, 0)));
  TF_AXIOM(
      Close(Checked(GfVec3d(-1, -1, 0), zUp).degrees, GfVec3d(0, 0, -135)));
  // On -X, around the up axis.
  auto back = Checked(GfVec3d(-3, 0, 0), yUp).degrees;
  TF_AXIOM(GfIsClose(std::abs(back[1]), 180.0, 1e-6) && back[0] == 0 &&
           back[2] == 0);
  back = Checked(GfVec3d(-3, 0, 0), zUp).degrees;
  TF_AXIOM(GfIsClose(std::abs(back[2]), 180.0, 1e-6) &&
           GfIsClose(back[0], 0.0, 1e-6) && GfIsClose(back[1], 0.0, 1e-6));
  // Along Z, where the angles around X and Z turn around the same axis.
  static_cast<void>(Checked(GfVec3d(0, 0, 4), yUp));
  static_cast<void>(Checked(GfVec3d(0, 0, -4), yUp));
  static_cast<void>(Checked(GfVec3d(-1, 2, 3), yUp));
}

void TestDistance() {
  const auto stage = UsdStage::CreateInMemory();
  TF_AXIOM(ED_NS::DistanceText(200.0, stage) == "200.0000");
  TF_AXIOM(UsdGeomSetStageMetersPerUnit(stage, 0.01));
  TF_AXIOM(ED_NS::DistanceText(200.0, stage) == "2.0000 m");
  TF_AXIOM(ED_NS::NumbersText({1.0, -2.5}) == "1.0000 -2.5000");
  TF_AXIOM(ED_NS::NumbersText(GfVec3d(1, 0, -2)) == "1.0000 0.0000 -2.0000");
}

// The line is as wide in pixels at each end, near or far.
void TestLine() {
  GfFrustum camera;
  camera.SetPerspective(90.0, 1.0, 1.0, 100.0);
  camera.SetPosition(GfVec3d(0, 0, 5));
  const GfMatrix4d toClip =
      camera.ComputeViewMatrix() * camera.ComputeProjectionMatrix();
  const GfVec3d first(-1, 0, 0);
  const GfVec3d second(1, 0, -10);
  const auto mesh = ED_NS::LineMesh(first, second, camera, 100);
  TF_AXIOM(mesh.points.size() == 4);
  const auto pixels = [&](std::size_t one, std::size_t other) {
    const GfVec3d from = toClip.Transform(GfVec3d(mesh.points[one]));
    const GfVec3d end = toClip.Transform(GfVec3d(mesh.points[other]));
    return 50.0 * GfVec2d(from[0] - end[0], from[1] - end[1]).GetLength();
  };
  TF_AXIOM(GfIsClose(pixels(0, 3), ED_NS::LineWidth, 1e-3));
  TF_AXIOM(GfIsClose(pixels(1, 2), ED_NS::LineWidth, 1e-3));

  // Without length, an empty quad.
  const auto empty = ED_NS::LineMesh(first, first, camera, 100);
  TF_AXIOM(empty.points[0] == empty.points[3]);
}

} // namespace

int main() {
  const TfErrorMark mark;
  TestPlane();
  TestRotation();
  TestDistance();
  TestLine();
  TF_AXIOM(mark.IsClean());
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
