// The default check level of cppcheck does not follow all the branches of this
// file. It reports this as a finding, which fails tools/check.sh.
// cppcheck-suppress-file normalCheckLevelMaxBranches
#include "usdeed/core/tool/gizmo.h"

#include "usdeed/core/action/transform.h"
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
// The scale handles, along their axis: a line from ScaleFrom to a box, which
// ends at 0.775.
constexpr double ScaleFrom = 0.2;
constexpr double BoxSize = 0.1;
constexpr double BoxAt = 0.775 - (BoxSize / 2);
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
  // A cone or a scale handle: a thick segment of its axis.
  const bool scale = IsScale(handle);
  const GfVec3d axis = gizmo.axes.at(Axis(handle)) * gizmo.unit;
  const auto from =
      PixelOf(gizmo, gizmo.center + axis * (scale ? ScaleFrom : ConeFrom));
  const auto end = PixelOf(
      gizmo, gizmo.center + axis * (scale ? BoxAt + (BoxSize / 2) : ConeTo));
  const double radius = scale ? BoxSize / 2 : ConeRadius;
  return from && end ? std::max(0.0, ToSegment(mouse, *from, *end) -
                                         (radius * UnitPixels))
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

// A box with its edges along X, Y and Z, from the corner `low` to `high`.
[[nodiscard]] ToolMesh Box(const GfVec3f &low, const GfVec3f &high) {
  ToolMesh mesh;
  // Bit 0 of the number of a corner is its X, bit 1 its Y, bit 2 its Z.
  constexpr unsigned Corners = 8;
  for (unsigned corner = 0; corner < Corners; ++corner) {
    mesh.points.emplace_back((corner & 1U) != 0 ? high[0] : low[0],
                             (corner & 2U) != 0 ? high[1] : low[1],
                             (corner & 4U) != 0 ? high[2] : low[2]);
  }
  for (const int index : {0, 4, 6, 2, 1, 3, 7, 5, 0, 1, 5, 4,
                          2, 6, 7, 3, 0, 2, 3, 1, 4, 5, 7, 6}) {
    mesh.faceVertexIndices.push_back(index);
  }
  constexpr std::size_t Faces = 6;
  mesh.faceVertexCounts.assign(Faces, 4);
  return mesh;
}

// The point under the mouse on the plane where the drag of a handle is
// measured, from the center of the gizmo.
[[nodiscard]] std::optional<GfVec3d>
OnDragPlane(const Gizmo &gizmo, Handle handle, const GfVec2d &mouse) {
  // A plane through the center. In the plane of the screen, the one that faces
  // the camera. On an axis, the plane that holds the axis and faces the camera
  // the most.
  GfVec3d normal = gizmo.camera.ComputeViewDirection();
  if (handle != Handle::Screen) {
    const GfVec3d &axis = gizmo.axes.at(Axis(handle));
    const GfVec3d toCenter = gizmo.center - gizmo.camera.GetPosition();
    normal = toCenter - axis * GfDot(toCenter, axis);
  }
  const GfRay ray = gizmo.camera.ComputePickRay(mouse);
  double distance = 0.0;
  // False when the plane is behind the eye on this ray.
  if (!ray.Intersect(GfPlane(normal.GetNormalized(), gizmo.center),
                     &distance)) {
    return std::nullopt;
  }
  const GfVec3d point = ray.GetPoint(distance) - gizmo.center;
  // Near the point where an axis goes to on the screen, a small move of the
  // mouse is a move without bounds in the scene.
  if (point.GetLength() >
      MaxReach * (gizmo.center - gizmo.camera.GetPosition()).GetLength()) {
    return std::nullopt;
  }
  return point;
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
  static const ToolMesh box = Box(GfVec3f(static_cast<float>(-BoxSize / 2)),
                                  GfVec3f(static_cast<float>(BoxSize / 2)));
  if (handle == Handle::Screen) {
    return center;
  }
  if (handle == Handle::RotateView) {
    return outer;
  }
  if (IsRotation(handle)) {
    return ring;
  }
  return IsScale(handle) ? box : cones.at(Axis(handle));
}

// The line of a scale handle, from 0 to 1 along X.
[[nodiscard]] const ToolMesh &LineShape() {
  constexpr auto Half = static_cast<float>(HandleLineWidth / 2);
  static const ToolMesh line =
      Box(GfVec3f(0.0F, -Half, -Half), GfVec3f(1.0F, Half, Half));
  return line;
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
  const bool screen = handle == Handle::Screen;
  const auto from = OnDragPlane(gizmo, handle, press);
  const auto end = OnDragPlane(gizmo, handle, mouse);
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

std::optional<GfVec3d> DragScale(const Gizmo &gizmo, Handle handle,
                                 const GfVec2d &press, const GfVec2d &mouse) {
  const auto from = OnDragPlane(gizmo, handle, press);
  const auto end = OnDragPlane(gizmo, handle, mouse);
  if (!from || !end) {
    return std::nullopt;
  }
  // The press is on the handle, so away from the center: no division by zero.
  const GfVec3d &axis = gizmo.axes.at(Axis(handle));
  GfVec3d scale(1.0);
  scale[Axis(handle)] =
      std::max(GfDot(*end, axis) / GfDot(*from, axis), MinTransformScale);
  return scale;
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
               std::optional<Handle> lit, const GfVec3d &scale) {
  for (const HandleInfo &info : HandleTable) {
    const Handle handle = info.handle;
    const bool screen = handle == Handle::Screen;
    const bool outer = handle == Handle::RotateView;
    ToolMesh mesh = Shape(handle);
    // A matrix of zeros hides a mesh without a change of its data.
    const double unit = IsShown(gizmo, handle) ? gizmo.unit : 0.0;
    const SdfPath path = SdfPath("/Transform").AppendChild(TfToken(info.name));
    GfVec3f color = Color(handle);
    if (handle == lit) {
      color = GfLerp(Lighter, color, GfVec3f(1.0F));
    }
    // A matrix takes a mesh to the world: its rows are where the X, Y and Z of
    // the mesh go, and where its origin goes.
    const auto place = [&](const SdfPath &meshPath, ToolMesh &placed,
                           const std::array<GfVec3d, 3> &rows,
                           const GfVec3d &origin) {
      placed.color = color;
      placed.matrix.SetIdentity();
      for (int row = 0; row < 3; ++row) {
        const GfVec3d axis = rows.at(static_cast<std::size_t>(row)) * unit;
        placed.matrix.SetRow3(row, axis);
      }
      placed.matrix.SetTranslateOnly(origin);
      viewport.SetMesh(meshPath, placed);
    };
    if (IsScale(handle)) {
      // Two meshes, a line and a box, so that a drag only changes matrices: the
      // line gets longer, and the box keeps its size. The line is along the X
      // of its mesh, which goes to the axis of the handle.
      const std::size_t index = Axis(handle);
      const GfVec3d &axis = gizmo.axes.at(index);
      const double boxAt = BoxAt * scale[index];
      const double length = std::max(0.0, boxAt - (BoxSize / 2) - ScaleFrom);
      const std::array<GfVec3d, 3> sides{gizmo.axes.at((index + 1) % 3),
                                         gizmo.axes.at((index + 2) % 3)};
      ToolMesh line = LineShape();
      place(path.GetParentPath().AppendChild(TfToken(path.GetName() + "Line")),
            line, {axis * length, sides[0], sides[1]},
            gizmo.center + axis * (ScaleFrom * unit));
      place(path, mesh, gizmo.axes, gizmo.center + axis * (boxAt * unit));
      continue;
    }
    // The cones are on the axes of the gizmo, the circles on those of the
    // camera: they face it. A half ring turns its front to the eye.
    std::array<GfVec3d, 3> axes = gizmo.axes;
    if (screen || outer) {
      axes = {CameraAxis(gizmo, 0), CameraAxis(gizmo, 1), CameraAxis(gizmo, 2)};
    } else if (IsRotation(handle)) {
      axes = RingFrame(gizmo, handle);
    }
    place(path, mesh, axes, gizmo.center);
  }
}

ED_NAMESPACE_CLOSE_SCOPE
