// The default check level of cppcheck does not follow all the branches of this
// file. It reports this as a finding, which fails tools/check.sh.
// cppcheck-suppress-file normalCheckLevelMaxBranches
#include "usdeed/core/tool/gizmo.h"

#include "usdeed/core/context/viewport.h"
#include "usdeed/ed.h"

#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/math.h>
#include <pxr/base/gf/matrix3d.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/plane.h>
#include <pxr/base/gf/ray.h>
#include <pxr/base/gf/vec2d.h>
#include <pxr/base/gf/vec2i.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/gf/vec3f.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

// The unit of the sizes below, in pixels. The sizes are close to Blender.
constexpr double UnitPixels = 75.0;
// The cones, along their axis.
// It is not the square root of 2.
// NOLINTNEXTLINE(modernize-use-std-numbers)
constexpr double ConeFrom = 1.415;
constexpr double ConeTo = 1.665;
constexpr double ConeRadius = 0.06;
// The circle of the center, and the width of its line, 2 pixels.
constexpr double CircleRadius = 0.2;
constexpr double HandleLineWidth = 2.0 / UnitPixels;
// The half rings of the axes, 3 pixels wide, and the outer ring.
constexpr double RingRadius = 1.0;
constexpr double RingWidth = 3.0 / UnitPixels;
constexpr double OuterRadius = 1.2;
// The segments of half a ring, in its mesh and for the mouse.
constexpr int HalfSegments = 32;
// The cosine of the smallest angle between the axis of a ring and the line from
// the eye to the center, under which the ring is seen from its side: about 11
// degrees from it.
constexpr double SideAlignment = 0.2;
// Below this length, a direction is only noise.
constexpr double Epsilon = 1e-6;
// The colors, in parts of 255.
constexpr float ColorParts = 255.0F;
// How much the color of the handle under the mouse goes to white.
constexpr double Lighter = 0.6;
// How far from a shape, in pixels, the mouse still takes it.
constexpr double Reach = 6.0;
// How far a drag goes from the center of the gizmo, in distances from the eye
// to the center.
constexpr double MaxReach = 5.0;
// The cosine of the smallest angle between an axis with a handle and the line
// from the eye to the center: about 18 degrees.
constexpr double MaxAlignment = 0.95;

[[nodiscard]] std::size_t Axis(Handle handle) { return InfoOf(handle).axis; }

// The pixel of a position of the mouse, from -1 to 1.
[[nodiscard]] GfVec2d Pixel(const Gizmo &gizmo, const GfVec2d &mouse) {
  return {(mouse[0] + 1.0) / 2 * gizmo.size[0],
          (mouse[1] + 1.0) / 2 * gizmo.size[1]};
}

// The axes as the rows of a matrix: from the axes of the gizmo to the world.
[[nodiscard]] GfMatrix3d AxesMatrix(const Gizmo &gizmo) {
  GfMatrix3d axes(1.0);
  for (int row = 0; row < 3; ++row) {
    axes.SetRow(row, gizmo.axes.at(static_cast<std::size_t>(row)));
  }
  return axes;
}

// A direction of the camera in the world: 0 is its right, 1 its up.
[[nodiscard]] GfVec3d CameraAxis(const Gizmo &gizmo, std::size_t axis) {
  return gizmo.camera.ComputeViewInverse().TransformDir(GfVec3d::Axis(axis));
}

// The directions of the half ring of an axis: to its point nearest to the eye,
// a quarter of a turn further, and the axis.
[[nodiscard]] std::array<GfVec3d, 3> RingFrame(const Gizmo &gizmo,
                                               Handle ring) {
  const GfVec3d &axis = gizmo.axes.at(Axis(ring));
  const GfVec3d toEye =
      (gizmo.camera.GetPosition() - gizmo.center).GetNormalized();
  GfVec3d front = toEye - axis * GfDot(toEye, axis);
  // The ring faces the eye: no point is nearer. Take the right half.
  if (front.GetLength() < Epsilon) {
    const GfVec3d right = CameraAxis(gizmo, 0);
    front = right - axis * GfDot(right, axis);
  }
  front.Normalize();
  return {front, GfCross(axis, front), axis};
}

// The pixel of a point of the world, with y up. Nothing behind the eye.
[[nodiscard]] std::optional<GfVec2d> PixelOf(const Gizmo &gizmo,
                                             const GfVec3d &point) {
  return ToPixel(gizmo.camera.ComputeViewMatrix() *
                     gizmo.camera.ComputeProjectionMatrix(),
                 point, gizmo.size);
}

[[nodiscard]] double ToSegment(const GfVec2d &point, const GfVec2d &from,
                               const GfVec2d &end) {
  const GfVec2d along = end - from;
  const double length = along.GetLengthSq();
  const double ratio =
      length > 0.0 ? std::clamp(GfDot(point - from, along) / length, 0.0, 1.0)
                   : 0.0;
  return (point - from - along * ratio).GetLength();
}

// The pixels from the mouse to the shape of a handle, 0 inside.
[[nodiscard]] double DistanceTo(const Gizmo &gizmo, Handle handle,
                                const GfVec2d &mouse) {
  constexpr double Far = std::numeric_limits<double>::max();
  if (!IsShown(gizmo, handle)) {
    return Far;
  }
  if (handle == Handle::Screen) {
    const auto center = PixelOf(gizmo, gizmo.center);
    return center ? std::max(0.0, (mouse - *center).GetLength() -
                                      (CircleRadius * UnitPixels))
                  : Far;
  }
  if (IsRotation(handle)) {
    // The shape is a line of segments between points of the ring.
    const bool outer = handle == Handle::RotateView;
    const double first = outer ? 0.0 : -std::numbers::pi / 2;
    const int segments = outer ? 2 * HalfSegments : HalfSegments;
    double nearest = Far;
    std::optional<GfVec2d> from;
    for (int i = 0; i <= segments; ++i) {
      const auto next = PixelOf(
          gizmo, RingPoint(gizmo, handle,
                           first + (std::numbers::pi * i / HalfSegments)));
      if (from && next) {
        nearest = std::min(nearest, ToSegment(mouse, *from, *next));
      }
      from = next;
    }
    return nearest;
  }
  const GfVec3d axis = gizmo.axes.at(Axis(handle)) * gizmo.unit;
  const auto from = PixelOf(gizmo, gizmo.center + axis * ConeFrom);
  const auto end = PixelOf(gizmo, gizmo.center + axis * ConeTo);
  return from && end ? std::max(0.0, ToSegment(mouse, *from, *end) -
                                         (ConeRadius * UnitPixels))
                     : Far;
}

// A cone along X. The other axes turn its points.
[[nodiscard]] ToolMesh Cone(std::size_t axis) {
  constexpr int Sides = 12;
  ToolMesh mesh;
  // `local` is along the cone, then across it.
  const auto add = [&](const GfVec3d &local) {
    GfVec3f point(0.0F);
    for (std::size_t i = 0; i < 3; ++i) {
      point[(axis + i) % 3] = static_cast<float>(local[i]);
    }
    mesh.points.push_back(point);
  };
  // The tip, the center of the base, then the circle of the base.
  add({ConeTo, 0.0, 0.0});
  add({ConeFrom, 0.0, 0.0});
  for (int i = 0; i < Sides; ++i) {
    const double angle = 2.0 * std::numbers::pi * i / Sides;
    add({ConeFrom, ConeRadius * std::cos(angle), ConeRadius * std::sin(angle)});
  }
  for (int i = 0; i < Sides; ++i) {
    const int here = 2 + i;
    const int next = 2 + ((i + 1) % Sides);
    // A side, and a part of the base.
    for (const int index : {0, here, next, 1, next, here}) {
      mesh.faceVertexIndices.push_back(index);
    }
    mesh.faceVertexCounts.push_back(3);
    mesh.faceVertexCounts.push_back(3);
  }
  return mesh;
}

// A flat circle of the plane XY: a ring of quads. It only faces the camera.
[[nodiscard]] ToolMesh Circle(double radius) {
  constexpr int Sides = 32;
  ToolMesh mesh;
  for (int i = 0; i < Sides; ++i) {
    const double angle = 2.0 * std::numbers::pi * i / Sides;
    const GfVec3d direction(std::cos(angle), std::sin(angle), 0.0);
    mesh.points.push_back(
        GfVec3f(direction * (radius - (HandleLineWidth / 2))));
    mesh.points.push_back(
        GfVec3f(direction * (radius + (HandleLineWidth / 2))));
    const int here = 2 * i;
    const int next = 2 * ((i + 1) % Sides);
    for (const int index : {here, here + 1, next + 1, next}) {
      mesh.faceVertexIndices.push_back(index);
    }
    mesh.faceVertexCounts.push_back(4);
  }
  return mesh;
}

// Half a ring of the plane XY, around +X: a tube, so that it still has a width
// when it is seen from its side.
[[nodiscard]] ToolMesh HalfRing() {
  constexpr int Sides = 6;
  ToolMesh mesh;
  for (int i = 0; i <= HalfSegments; ++i) {
    const int fromMiddle = i - (HalfSegments / 2);
    const double angle =
        std::numbers::pi * fromMiddle / static_cast<double>(HalfSegments);
    const GfVec3d direction(std::cos(angle), std::sin(angle), 0.0);
    for (int j = 0; j < Sides; ++j) {
      const double around = 2.0 * std::numbers::pi * j / Sides;
      mesh.points.push_back(GfVec3f(
          direction * (RingRadius + (RingWidth / 2 * std::cos(around))) +
          GfVec3d::ZAxis() * (RingWidth / 2 * std::sin(around))));
    }
  }
  for (int i = 0; i < HalfSegments; ++i) {
    for (int j = 0; j < Sides; ++j) {
      const int here = i * Sides;
      const int next = here + Sides;
      const int other = (j + 1) % Sides;
      for (const int index : {here + j, next + j, next + other, here + other}) {
        mesh.faceVertexIndices.push_back(index);
      }
      mesh.faceVertexCounts.push_back(4);
    }
  }
  return mesh;
}

// The shapes of the handles never change: they are made once, at the first
// draw, and a drag only changes their matrices and colors. Their arrays are
// shared with the copies, so SetMesh() sees in no time that the data is the
// same.
[[nodiscard]] const ToolMesh &Shape(Handle handle) {
  static const std::array<ToolMesh, 3> cones{Cone(0), Cone(1), Cone(2)};
  static const ToolMesh center = Circle(CircleRadius);
  static const ToolMesh outer = Circle(OuterRadius);
  static const ToolMesh ring = HalfRing();
  if (handle == Handle::Screen) {
    return center;
  }
  if (handle == Handle::RotateView) {
    return outer;
  }
  return IsRotation(handle) ? ring : cones.at(Axis(handle));
}

// #ff3352, #8bdc00, #2890ff, and a white that can still get lighter.
[[nodiscard]] GfVec3f Color(Handle handle) {
  constexpr std::array<std::array<int, 3>, 4> Colors{{{0xff, 0x33, 0x52},
                                                      {0x8b, 0xdc, 0x00},
                                                      {0x28, 0x90, 0xff},
                                                      {0xdd, 0xdd, 0xdd}}};
  const auto [red, green, blue] = Colors.at(Axis(handle));
  return {static_cast<float>(red) / ColorParts,
          static_cast<float>(green) / ColorParts,
          static_cast<float>(blue) / ColorParts};
}

} // namespace

std::optional<Gizmo> MakeGizmo(const GfVec3d &center,
                               const std::array<GfVec3d, 3> &axes,
                               const GfFrustum &camera, const GfVec2i &size) {
  const double depth =
      GfDot(center - camera.GetPosition(), camera.ComputeViewDirection());
  if (depth <= camera.GetNearFar().GetMin()) {
    return std::nullopt;
  }
  const double unit = UnitPixels * PixelLength(camera, size[1], depth);
  return Gizmo{.center = center,
               .axes = axes,
               .camera = camera,
               .size = size,
               .unit = unit};
}

bool IsShown(const Gizmo &gizmo, Handle handle) {
  if (handle == Handle::Screen || IsRotation(handle)) {
    return true;
  }
  const GfVec3d toCenter =
      (gizmo.center - gizmo.camera.GetPosition()).GetNormalized();
  return std::abs(GfDot(gizmo.axes.at(Axis(handle)), toCenter)) <= MaxAlignment;
}

GfVec3d RingPoint(const Gizmo &gizmo, Handle ring, double angle) {
  const bool outer = ring == Handle::RotateView;
  const std::array<GfVec3d, 3> frame =
      outer ? std::array<GfVec3d, 3>{CameraAxis(gizmo, 0), CameraAxis(gizmo, 1),
                                     CameraAxis(gizmo, 2)}
            : RingFrame(gizmo, ring);
  return gizmo.center +
         (frame[0] * std::cos(angle) + frame[1] * std::sin(angle)) *
             ((outer ? OuterRadius : RingRadius) * gizmo.unit);
}

std::optional<Handle> HandleAt(const Gizmo &gizmo, const GfVec2d &mouse) {
  const GfVec2d pixel = Pixel(gizmo, mouse);
  std::optional<Handle> found;
  double nearest = Reach;
  for (const HandleInfo &info : HandleTable) {
    const Handle handle = info.handle;
    const double distance = DistanceTo(gizmo, handle, pixel);
    if (distance <= nearest) {
      found = handle;
      nearest = distance;
    }
  }
  return found;
}

std::optional<GfVec3d> DragMove(const Gizmo &gizmo, Handle handle,
                                const GfVec2d &press, const GfVec2d &mouse) {
  // The mouse is on a plane through the center. In the plane of the screen,
  // the one that faces the camera. On an axis, the plane that holds the axis
  // and faces the camera the most.
  const bool screen = handle == Handle::Screen;
  GfVec3d normal = gizmo.camera.ComputeViewDirection();
  if (!screen) {
    const GfVec3d &axis = gizmo.axes.at(Axis(handle));
    const GfVec3d toCenter = gizmo.center - gizmo.camera.GetPosition();
    normal = toCenter - axis * GfDot(toCenter, axis);
  }
  const GfPlane plane(normal.GetNormalized(), gizmo.center);
  const auto point = [&](const GfVec2d &at) -> std::optional<GfVec3d> {
    const GfRay ray = gizmo.camera.ComputePickRay(at);
    double distance = 0.0;
    // False when the plane is behind the eye on this ray.
    if (!ray.Intersect(plane, &distance)) {
      return std::nullopt;
    }
    const GfVec3d reached = ray.GetPoint(distance);
    // Near the point where an axis goes to on the screen, a small move of the
    // mouse is a move without bounds in the scene.
    if ((reached - gizmo.center).GetLength() >
        MaxReach * (gizmo.center - gizmo.camera.GetPosition()).GetLength()) {
      return std::nullopt;
    }
    return reached;
  };
  const auto from = point(press);
  const auto end = point(mouse);
  if (!from || !end) {
    return std::nullopt;
  }
  if (screen) {
    // From the world to the axes of the gizmo.
    return (*end - *from) * AxesMatrix(gizmo).GetInverse();
  }
  GfVec3d move(0.0);
  move[Axis(handle)] = GfDot(*end - *from, gizmo.axes.at(Axis(handle)));
  return move;
}

double DragTurn(const Gizmo &gizmo, Handle ring, const GfVec2d &from,
                const GfVec2d &until) {
  // Positive when the axis points away from the eye. The one of the outer ring
  // points to the eye: the center is in front of the camera.
  double away = -1.0;
  if (ring != Handle::RotateView) {
    away = GfDot(gizmo.axes.at(Axis(ring)),
                 (gizmo.center - gizmo.camera.GetPosition()).GetNormalized());
  }
  const GfVec2d start = Pixel(gizmo, from);
  const GfVec2d end = Pixel(gizmo, until);
  if (ring != Handle::RotateView && std::abs(away) < SideAlignment) {
    // Where a positive rotation moves the front of the ring, on the screen.
    const GfVec3d moves = RingFrame(gizmo, ring)[1];
    const GfVec2d along = GfVec2d(GfDot(moves, CameraAxis(gizmo, 0)),
                                  GfDot(moves, CameraAxis(gizmo, 1)))
                              .GetNormalized();
    return GfRadiansToDegrees(GfDot(end - start, along) /
                              (RingRadius * UnitPixels));
  }
  // There is always a pixel: MakeGizmo() refuses a center that is not in front
  // of the camera.
  const GfVec2d center = PixelOf(gizmo, gizmo.center).value_or(GfVec2d(0.0));
  const GfVec2d before = start - center;
  const GfVec2d after = end - center;
  // Counterclockwise on the screen, from -180 to 180 degrees.
  const double turn = GfRadiansToDegrees(std::atan2(
      (before[0] * after[1]) - (before[1] * after[0]), GfDot(before, after)));
  // Seen from behind, a rotation goes clockwise.
  return away > 0.0 ? -turn : turn;
}

GfVec3d DragRotate(const Gizmo &gizmo, Handle ring, double degrees) {
  if (ring == Handle::RotateView) {
    // Around the axis that points from the screen to the user. The action takes
    // the angle from the length of the vector, and its axis from the sum of the
    // axes of the gizmo, so go from the world to them.
    const GfVec3d axis =
        -gizmo.camera.ComputeViewDirection() * AxesMatrix(gizmo).GetInverse();
    return axis.GetNormalized() * degrees;
  }
  GfVec3d rotate(0.0);
  rotate[Axis(ring)] = degrees;
  return rotate;
}

void DrawGizmo(ViewportState &viewport, const Gizmo &gizmo,
               std::optional<Handle> lit) {
  for (const HandleInfo &info : HandleTable) {
    const Handle handle = info.handle;
    const bool screen = handle == Handle::Screen;
    const bool outer = handle == Handle::RotateView;
    ToolMesh mesh = Shape(handle);
    // The cones are on the axes of the gizmo, the circles on those of the
    // camera: they face it. A half ring turns its front to the eye.
    std::array<GfVec3d, 3> axes = gizmo.axes;
    if (screen || outer) {
      axes = {CameraAxis(gizmo, 0), CameraAxis(gizmo, 1), CameraAxis(gizmo, 2)};
    } else if (IsRotation(handle)) {
      axes = RingFrame(gizmo, handle);
    }
    mesh.color = Color(handle);
    if (handle == lit) {
      mesh.color = GfLerp(Lighter, mesh.color, GfVec3f(1.0F));
    }
    // A matrix of zeros hides a mesh without a change of its data.
    const double scale = IsShown(gizmo, handle) ? gizmo.unit : 0.0;
    mesh.matrix.SetIdentity();
    for (int row = 0; row < 3; ++row) {
      const GfVec3d axis = axes.at(static_cast<std::size_t>(row)) * scale;
      mesh.matrix.SetRow3(row, axis);
    }
    mesh.matrix.SetTranslateOnly(gizmo.center);
    viewport.SetMesh(SdfPath("/Transform").AppendChild(TfToken(info.name)),
                     mesh);
  }
}

ED_NAMESPACE_CLOSE_SCOPE
