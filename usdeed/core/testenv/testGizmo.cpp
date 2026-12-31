// What the gizmo of the Transform tool computes: its size, the handle under the
// mouse, the move of a drag, and its meshes. No window.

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
  TF_AXIOM(!ED_NS::HandleAt(gizmo, Over(0.8, 0)));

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
  for (const char *name : {"X", "Y", "Screen"}) {
    const GfMatrix4d matrix = Matrix(viewport, name);
    TF_AXIOM(Close(matrix.ExtractTranslation(), gizmo.center));
    TF_AXIOM(GfIsClose(matrix.GetRow3(0).GetLength(), 2.0, 1e-9));
  }
  // The one of the hidden axis has no size.
  TF_AXIOM(Matrix(viewport, "Z").GetRow3(0) == GfVec3d(0.0));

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
  TestDrag();
  TestMeshes();
  TF_AXIOM(mark.IsClean());
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
