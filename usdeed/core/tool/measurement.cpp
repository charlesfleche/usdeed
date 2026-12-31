#include "usdeed/core/tool/measurement.h"
#include "usdeed/core/panel/numbers.h"
#include "usdeed/core/tool/angles.h"

#include "usdeed/core/context/viewport.h"
#include "usdeed/ed.h"

#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/math.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/ray.h>
#include <pxr/base/gf/rotation.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/gf/vec3f.h>
#include <pxr/pxr.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usdGeom/metrics.h>
#include <pxr/usd/usdGeom/xformCommonAPI.h>

#include <cmath>
#include <initializer_list>
#include <optional>
#include <string>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

constexpr double HalfTurn = 180.0;

} // namespace

GfVec3d PointUnderMouse(const ViewportState &viewport, const GfVec3d &through) {
  if (const auto hit = viewport.PickScene()) {
    return hit->point;
  }
  const GfRay ray = viewport.GetMouseRay();
  const GfVec3d normal = viewport.GetCamera().ComputeViewDirection();
  // The ray goes forward, so it is never along the plane. The plane is in
  // front of the camera: it goes through the origin, which the camera looks
  // at, or through a point that was picked.
  return ray.GetPoint(GfDot(through - ray.GetStartPoint(), normal) /
                      GfDot(ray.GetDirection(), normal));
}

// The two vectors are the ones of the header, in its order.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
std::optional<LineRotation> RotationFromX(const GfVec3d &line,
                                          const GfVec3d &upAxis) {
  const double length = line.GetLength();
  if (length == 0.0) {
    return std::nullopt;
  }
  const GfVec3d across = GfCross(GfVec3d::XAxis(), line);
  const double sine = across.GetLength();
  // Along X, `across` is only noise: any axis across X does.
  const double tolerance = 1e-9;
  const bool alongX = sine <= tolerance * length;
  // Along X, no turn, or half a turn for -X.
  const double flat = line[0] < 0 ? HalfTurn : 0.0;
  const double angle =
      alongX ? flat : GfRadiansToDegrees(std::atan2(sine, line[0]));
  const GfRotation rotation(alongX ? upAxis : across, angle);

  // Near zero: the angles with the smaller turns. A line on the ground has
  // then only the angle around the up axis, not also two half turns.
  return LineRotation{.quat = rotation.GetQuat(),
                      .degrees =
                          ToAngles(GfMatrix4d().SetRotate(rotation),
                                   UsdGeomXformCommonAPI::RotationOrderXYZ,
                                   GfVec3d(0.0))};
}

std::string DistanceText(double distance, const UsdStageWeakPtr &stage) {
  if (UsdGeomStageHasAuthoredMetersPerUnit(stage)) {
    return NumbersText({distance * UsdGeomGetStageMetersPerUnit(stage)}) + " m";
  }
  return NumbersText({distance});
}

ToolMesh LineMesh(const GfVec3d &first, const GfVec3d &second,
                  const GfFrustum &camera, int imageHeight) {
  const GfVec3d eye = camera.GetPosition();
  const GfVec3d view = camera.ComputeViewDirection();
  // Across the line, as seen from the eye. Zero for a line without length, or
  // along the view: the quad is then empty.
  GfVec3d side = GfCross(first - eye, second - eye);
  side.Normalize();
  // Half of the width, in units of the scene, at a distance of one unit.
  const double half = LineWidth / 2 * PixelLength(camera, imageHeight, 1.0);
  const GfVec3d atFirst = side * (half * GfDot(first - eye, view));
  const GfVec3d atSecond = side * (half * GfDot(second - eye, view));

  ToolMesh mesh;
  mesh.points = {GfVec3f(first + atFirst), GfVec3f(second + atSecond),
                 GfVec3f(second - atSecond), GfVec3f(first - atFirst)};
  mesh.faceVertexCounts = {4};
  mesh.faceVertexIndices = {0, 1, 2, 3};
  mesh.color = GfVec3f(1.0F, 1.0F, 0.0F);
  return mesh;
}

ED_NAMESPACE_CLOSE_SCOPE
