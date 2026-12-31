// What the gizmo of the Transform tool computes: its size, the handle under the
// mouse, the move of a drag, and its meshes. No window.

#include "usdeed/core/action/transform.h"
#include "usdeed/core/context/viewport.h"
#include "usdeed/core/tool/gizmo.h"
#include "usdeed/ed.h"
#include <usdeed/base/context/context.h>

#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/math.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/vec2d.h>
#include <pxr/base/gf/vec2i.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/base/tf/token.h>
#include <pxr/imaging/hd/sceneIndex.h>
#include <pxr/imaging/hd/xformSchema.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>

#include <array>
#include <cstddef>
#include <numbers>
#include <optional>

PXR_NAMESPACE_USING_DIRECTIVE

// The numbers are the values of the tests.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using ED_NS::Gizmo;
using ED_NS::Handle;

// Gf's functions do not throw.
// NOLINTNEXTLINE(cert-err58-cpp)
const std::array<GfVec3d, 3> WorldAxes{GfVec3d::XAxis(), GfVec3d::YAxis(),
                                       GfVec3d::ZAxis()};

[[nodiscard]] bool Close(const GfVec3d &one, const GfVec3d &other) {
  return GfIsClose(one, other, 1e-6);
}

// From z = 10, along -z, with a field of view of 90 degrees: at z = 0, the
// image of 1500 x 1500 pixels goes from -10 to 10. So 75 pixels are 1 unit.
[[nodiscard]] GfFrustum Camera() {
  GfFrustum camera;
  camera.SetPerspective(90.0, 1.0, 1.0, 100.0);
  camera.SetPosition(GfVec3d(0, 0, 10));
  return camera;
}

// The position of the mouse over the point (x, y, 0).
[[nodiscard]] GfVec2d Over(double alongX, double alongY) {
  return {alongX / 10.0, alongY / 10.0};
}

[[nodiscard]] Gizmo Made(const GfVec3d &center = GfVec3d(0.0),
                         const std::array<GfVec3d, 3> &axes = WorldAxes) {
  const auto gizmo =
      ED_NS::MakeGizmo(center, axes, Camera(), GfVec2i(1500, 1500));
  TF_AXIOM(gizmo);
  return gizmo.value_or(Gizmo{});
}

void TestSize() {
  TF_AXIOM(GfIsClose(Made().unit, 1.0, 1e-9));
  // Twice as far, twice as long in the world.
  TF_AXIOM(GfIsClose(Made(GfVec3d(0, 0, -10)).unit, 2.0, 1e-9));
  // Behind the eye.
  TF_AXIOM(!ED_NS::MakeGizmo(GfVec3d(0, 0, 20), WorldAxes, Camera(),
                             GfVec2i(1500, 1500)));
}

void TestHandles() {
  const Gizmo gizmo = Made();
  // Z points to the camera.
  TF_AXIOM(ED_NS::IsShown(gizmo, Handle::X));
  TF_AXIOM(ED_NS::IsShown(gizmo, Handle::Y));
  TF_AXIOM(!ED_NS::IsShown(gizmo, Handle::Z));
  TF_AXIOM(ED_NS::IsShown(gizmo, Handle::Screen));

  TF_AXIOM(ED_NS::HandleAt(gizmo, Over(1.5, 0)) == Handle::X);
  TF_AXIOM(ED_NS::HandleAt(gizmo, Over(0, 1.5)) == Handle::Y);
  // Inside the circle, also where Z would be.
  TF_AXIOM(ED_NS::HandleAt(gizmo, Over(0, 0)) == Handle::Screen);
  TF_AXIOM(ED_NS::HandleAt(gizmo, Over(0.1, -0.1)) == Handle::Screen);
  // Near a cone, and too far from it.
  TF_AXIOM(ED_NS::HandleAt(gizmo, Over(1.5, 0.12)) == Handle::X);
  TF_AXIOM(!ED_NS::HandleAt(gizmo, Over(1.5, 0.2)));
  TF_AXIOM(!ED_NS::HandleAt(gizmo, Over(-0.4, 0.4)));

  // Off the center of the image, Z has a handle.
  const Gizmo side = Made(GfVec3d(5, 0, 0));
  TF_AXIOM(ED_NS::IsShown(side, Handle::Z));

  // In a very low image, the unit is long in the world: a cone can end behind
  // the eye. It then has no pixel to take.
  const auto low = ED_NS::MakeGizmo(
      GfVec3d(0.0),
      {GfVec3d(0.6, 0, 0.8), GfVec3d::YAxis(), GfVec3d(-0.8, 0, 0.6)}, Camera(),
      GfVec2i(50, 50));
  TF_AXIOM(low && ED_NS::IsShown(*low, Handle::X));
  TF_AXIOM(ED_NS::HandleAt(low.value_or(Gizmo{}), Over(0, 0)) != Handle::X);
}

void TestRings() {
  const Gizmo gizmo = Made();
  // X and Y are seen from their side: a line through the center.
  // Between the end of the scale handle of Y and the end of the ring.
  TF_AXIOM(ED_NS::HandleAt(gizmo, Over(0, 0.9)) == Handle::RotateX);
  TF_AXIOM(ED_NS::HandleAt(gizmo, Over(-0.6, 0)) == Handle::RotateY);
  // Z faces the camera: its right half only.
  TF_AXIOM(ED_NS::HandleAt(gizmo, Over(0.707, 0.707)) == Handle::RotateZ);
  TF_AXIOM(!ED_NS::HandleAt(gizmo, Over(-0.707, 0.707)));
  // The outer ring, all around.
  TF_AXIOM(ED_NS::HandleAt(gizmo, Over(-1.2, 0)) == Handle::RotateView);
  TF_AXIOM(ED_NS::HandleAt(gizmo, Over(0, -1.2)) == Handle::RotateView);

  // Off the center of the image, the eye is on the left of the gizmo: so is the
  // half of Z in front.
  const Gizmo side = Made(GfVec3d(5, 0, 0));
  TF_AXIOM(ED_NS::HandleAt(side, Over(4.293, 0.707)) == Handle::RotateZ);
  TF_AXIOM(ED_NS::HandleAt(side, Over(5.707, 0.707)) != Handle::RotateZ);

  // The middle of a half ring is its point nearest to the eye.
  TF_AXIOM(Close(ED_NS::RingPoint(gizmo, Handle::RotateX, 0), {0, 0, 1}));
  TF_AXIOM(Close(ED_NS::RingPoint(gizmo, Handle::RotateY, 0), {0, 0, 1}));
  TF_AXIOM(Close(ED_NS::RingPoint(gizmo, Handle::RotateView, 0), {1.2, 0, 0}));
}

void TestScaleHandles() {
  const Gizmo gizmo = Made();
  // The scale handles win over the rings that are seen from their side.
  TF_AXIOM(ED_NS::HandleAt(gizmo, Over(0.5, 0)) == Handle::ScaleX);
  TF_AXIOM(ED_NS::HandleAt(gizmo, Over(0, 0.725)) == Handle::ScaleY);
  // Z points to the camera: no handle. Off the center of the image, it has one,
  // which points to the middle of the image.
  TF_AXIOM(!ED_NS::IsShown(gizmo, Handle::ScaleZ));
  const Gizmo side = Made(GfVec3d(5, 0, 0));
  TF_AXIOM(ED_NS::IsShown(side, Handle::ScaleZ));

  // The factor is the ratio of the distances from the center, along the axis.
  auto scale =
      ED_NS::DragScale(gizmo, Handle::ScaleX, Over(0.5, 0), Over(1.5, 2));
  TF_AXIOM(scale && Close(*scale, GfVec3d(3, 1, 1)));
  scale = ED_NS::DragScale(gizmo, Handle::ScaleY, Over(0, 0.6), Over(0, 0.3));
  TF_AXIOM(scale && Close(*scale, GfVec3d(1, 0.5, 1)));
  // At the center and past it, it stops at a small positive value.
  for (const double target : {0.0, -3.0}) {
    scale =
        ED_NS::DragScale(gizmo, Handle::ScaleX, Over(0.5, 0), Over(target, 0));
    TF_AXIOM(scale && Close(*scale, GfVec3d(ED_NS::MinTransformScale, 1, 1)));
  }
  // Past the point where the axis goes to on the screen, as for a move.
  const Gizmo far = Made(GfVec3d(0.0), {GfVec3d(1, 0, -1).GetNormalized(),
                                        GfVec3d::YAxis(), GfVec3d::XAxis()});
  TF_AXIOM(!ED_NS::DragScale(far, Handle::ScaleX, Over(0.5, 0), Over(20, 0)));
  TF_AXIOM(!ED_NS::DragScale(far, Handle::ScaleX, Over(20, 0), Over(0.5, 0)));
}

void TestTurn() {
  const Gizmo gizmo = Made();
  const auto turn = [](const Gizmo &made, Handle ring, const GfVec2d &from,
                       const GfVec2d &until) {
    return ED_NS::DragTurn(made, ring, from, until);
  };
  // Five quarters of a turn, counterclockwise, add to more than one turn.
  const std::array<GfVec2d, 4> around{Over(1, 0), Over(0, 1), Over(-1, 0),
                                      Over(0, -1)};
  double sum = 0.0;
  for (std::size_t i = 0; i < 5; ++i) {
    sum +=
        turn(gizmo, Handle::RotateZ, around.at(i % 4), around.at((i + 1) % 4));
  }
  TF_AXIOM(GfIsClose(sum, 450.0, 1e-6));
  // The distance to the center does not count.
  TF_AXIOM(GfIsClose(turn(gizmo, Handle::RotateView, Over(3, 0), Over(0, 0.5)),
                     90.0, 1e-6));
  TF_AXIOM(GfIsClose(turn(gizmo, Handle::RotateZ, Over(0, 1), Over(1, 0)),
                     -90.0, 1e-6));
  // An axis that points away from the eye turns the other way.
  const Gizmo behind = Made(
      GfVec3d(0.0), {GfVec3d::XAxis(), -GfVec3d::YAxis(), -GfVec3d::ZAxis()});
  TF_AXIOM(GfIsClose(turn(behind, Handle::RotateZ, Over(1, 0), Over(0, 1)),
                     -90.0, 1e-6));

  // Seen from its side, X points to the right: a positive rotation moves its
  // front down. A move by the radius is one radian.
  const double radian = 180.0 / std::numbers::pi;
  TF_AXIOM(GfIsClose(turn(gizmo, Handle::RotateX, Over(0, 0.5), Over(0, -0.5)),
                     radian, 1e-6));
  // Across the line, nothing turns.
  TF_AXIOM(GfIsClose(turn(gizmo, Handle::RotateX, Over(0, 0), Over(1, 0)), 0.0,
                     1e-6));
  // A long move makes more than one turn too.
  TF_AXIOM(GfIsClose(turn(gizmo, Handle::RotateX, Over(0, 4), Over(0, -4)),
                     8 * radian, 1e-6));

  // The parameter of the action.
  TF_AXIOM(Close(ED_NS::DragRotate(gizmo, Handle::RotateY, 450), {0, 450, 0}));
  TF_AXIOM(
      Close(ED_NS::DragRotate(gizmo, Handle::RotateView, -30), {0, 0, -30}));
  // The view direction, in turned axes.
  const Gizmo turned = Made(
      GfVec3d(0.0), {GfVec3d::ZAxis(), GfVec3d::XAxis(), GfVec3d::YAxis()});
  TF_AXIOM(
      Close(ED_NS::DragRotate(turned, Handle::RotateView, 30), {30, 0, 0}));
  // With axes that are not at right angles, the length is still the angle.
  const Gizmo skewed = Made(GfVec3d(0.0), {GfVec3d::XAxis(), GfVec3d::YAxis(),
                                           GfVec3d(1, 0, 1).GetNormalized()});
  const GfVec3d rotate = ED_NS::DragRotate(skewed, Handle::RotateView, 30);
  TF_AXIOM(GfIsClose(rotate.GetLength(), 30.0, 1e-9));
  TF_AXIOM(Close(
      (skewed.axes[0] * rotate[0] + skewed.axes[2] * rotate[2]).GetNormalized(),
      {0, 0, 1}));
}

void TestDrag() {
  const Gizmo gizmo = Made();
  // On an axis, only the part of the move along it counts.
  auto move = ED_NS::DragMove(gizmo, Handle::X, Over(1.5, 0), Over(4.5, 2));
  TF_AXIOM(move && Close(*move, GfVec3d(3, 0, 0)));
  move = ED_NS::DragMove(gizmo, Handle::Y, Over(0, 1.5), Over(1, -0.5));
  TF_AXIOM(move && Close(*move, GfVec3d(0, -2, 0)));
  // In the plane of the screen.
  move = ED_NS::DragMove(gizmo, Handle::Screen, Over(0, 0), Over(1, 2));
  TF_AXIOM(move && Close(*move, GfVec3d(1, 2, 0)));

  // With turned axes, the move is along them.
  const Gizmo turned = Made(
      GfVec3d(0.0), {GfVec3d::YAxis(), -GfVec3d::XAxis(), GfVec3d::ZAxis()});
  move = ED_NS::DragMove(turned, Handle::Screen, Over(0, 0), Over(1, 2));
  TF_AXIOM(move && Close(*move, GfVec3d(2, -1, 0)));
  move = ED_NS::DragMove(turned, Handle::X, Over(0, 1), Over(0, 3));
  TF_AXIOM(move && Close(*move, GfVec3d(2, 0, 0)));

  // An axis that goes away from the camera, at 45 degrees: on the screen, it
  // goes to a point. Past this point, no part of the axis is under the mouse.
  const std::array<GfVec3d, 3> away{GfVec3d(1, 0, -1).GetNormalized(),
                                    GfVec3d::YAxis(), GfVec3d::XAxis()};
  const Gizmo far = Made(GfVec3d(0.0), away);
  move = ED_NS::DragMove(far, Handle::X, Over(0, 0), Over(2, 0));
  TF_AXIOM(move && (*move)[0] > 0.0);
  // At 90 % of the way to it, the move is too far for a small move of the
  // mouse.
  TF_AXIOM(!ED_NS::DragMove(far, Handle::X, Over(0, 0), Over(9, 0)));
  TF_AXIOM(!ED_NS::DragMove(far, Handle::X, Over(0, 0), Over(20, 0)));
  TF_AXIOM(!ED_NS::DragMove(far, Handle::X, Over(20, 0), Over(0, 0)));
}

[[nodiscard]] GfMatrix4d Matrix(const ED_NS::ViewportState &viewport,
                                const char *name) {
  const HdSceneIndexPrim prim = viewport.GetSceneIndex()->GetPrim(
      SdfPath("/Transform").AppendChild(TfToken(name)));
  TF_AXIOM(prim.dataSource);
  return HdXformSchema::GetFromParent(prim.dataSource)
      .GetMatrix()
      ->GetTypedValue(0);
}

void TestMeshes() {
  ED_NS::Context ctx;
  auto &viewport = ctx.Get<ED_NS::ViewportState>();
  const Gizmo gizmo = Made(GfVec3d(0, 0, -10));
  ED_NS::DrawGizmo(viewport, gizmo, std::nullopt);
  // Each mesh is at the center, with the size of the gizmo.
  for (const char *name :
       {"X", "Y", "Screen", "RotateX", "RotateY", "RotateZ", "RotateView"}) {
    const GfMatrix4d matrix = Matrix(viewport, name);
    TF_AXIOM(Close(matrix.ExtractTranslation(), gizmo.center));
    TF_AXIOM(GfIsClose(matrix.GetRow3(0).GetLength(), 2.0, 1e-9));
  }
  // The one of the hidden axis has no size.
  TF_AXIOM(Matrix(viewport, "Z").GetRow3(0) == GfVec3d(0.0));

  // A scale handle: the box ends at 0.775 units, and the line goes to it.
  const auto along = [&](const char *name) {
    return Matrix(viewport, name).ExtractTranslation()[0];
  };
  const auto length = [&] {
    return Matrix(viewport, "ScaleXLine").GetRow3(0).GetLength();
  };
  TF_AXIOM(GfIsClose(along("ScaleX"), 0.725 * 2, 1e-9));
  TF_AXIOM(GfIsClose(along("ScaleXLine"), 0.2 * 2, 1e-9));
  TF_AXIOM(GfIsClose(length(), 0.475 * 2, 1e-9));
  // During a drag, the box goes to the factor of the scale, and keeps its size.
  ED_NS::DrawGizmo(viewport, gizmo, std::nullopt, GfVec3d(2, 1, 1));
  TF_AXIOM(GfIsClose(along("ScaleX"), 1.45 * 2, 1e-9));
  TF_AXIOM(
      GfIsClose(Matrix(viewport, "ScaleX").GetRow3(0).GetLength(), 2.0, 1e-9));
  TF_AXIOM(GfIsClose(length(), 1.2 * 2, 1e-9));
  // Near the center, no line is left.
  ED_NS::DrawGizmo(viewport, gizmo, std::nullopt, GfVec3d(0.1, 1, 1));
  TF_AXIOM(length() == 0.0);

  // The color of the lit handle changes.
  const auto color = [&] {
    return viewport.GetSceneIndex()
        ->GetPrim(SdfPath("/Transform/X"))
        .dataSource;
  };
  const auto plain = color();
  ED_NS::DrawGizmo(viewport, gizmo, std::nullopt);
  TF_AXIOM(color() == plain);
  ED_NS::DrawGizmo(viewport, gizmo, Handle::X);
  TF_AXIOM(color() != plain);
}

} // namespace

int main() {
  const TfErrorMark mark;
  TestSize();
  TestHandles();
  TestRings();
  TestScaleHandles();
  TestTurn();
  TestDrag();
  TestMeshes();
  TF_AXIOM(mark.IsClean());
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
