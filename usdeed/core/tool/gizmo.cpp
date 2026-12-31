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

// A circle of the plane XY: a ring of quads.
[[nodiscard]] ToolMesh Circle() {
  constexpr int Sides = 32;
  ToolMesh mesh;
  for (int i = 0; i < Sides; ++i) {
    const double angle = 2.0 * std::numbers::pi * i / Sides;
    const GfVec3d direction(std::cos(angle), std::sin(angle), 0.0);
    mesh.points.push_back(
        GfVec3f(direction * (CircleRadius - (HandleLineWidth / 2))));
    mesh.points.push_back(
        GfVec3f(direction * (CircleRadius + (HandleLineWidth / 2))));
    const int here = 2 * i;
    const int next = 2 * ((i + 1) % Sides);
    for (const int index : {here, here + 1, next + 1, next}) {
      mesh.faceVertexIndices.push_back(index);
    }
    mesh.faceVertexCounts.push_back(4);
  }
  return mesh;
}

// The shapes of the handles never change: they are made once, at the first
// draw, and a drag only changes their matrices and colors. Their arrays are
// shared with the copies, so SetMesh() sees in no time that the data is the
// same.
[[nodiscard]] const ToolMesh &Shape(Handle handle) {
  static const std::array<ToolMesh, 3> cones{Cone(0), Cone(1), Cone(2)};
  static const ToolMesh center = Circle();
  return handle == Handle::Screen ? center : cones.at(Axis(handle));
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
  if (handle == Handle::Screen) {
    return true;
  }
  const GfVec3d toCenter =
      (gizmo.center - gizmo.camera.GetPosition()).GetNormalized();
  return std::abs(GfDot(gizmo.axes.at(Axis(handle)), toCenter)) <= MaxAlignment;
}

std::optional<Handle> HandleAt(const Gizmo &gizmo, const GfVec2d &mouse) {
  const GfVec2d pixel((mouse[0] + 1.0) * 0.5 * gizmo.size[0],
                      (mouse[1] + 1.0) * 0.5 * gizmo.size[1]);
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
    const GfMatrix3d axes(gizmo.axes[0][0], gizmo.axes[0][1], gizmo.axes[0][2],
                          gizmo.axes[1][0], gizmo.axes[1][1], gizmo.axes[1][2],
                          gizmo.axes[2][0], gizmo.axes[2][1], gizmo.axes[2][2]);
    return (*end - *from) * axes.GetInverse();
  }
  GfVec3d move(0.0);
  move[Axis(handle)] = GfDot(*end - *from, gizmo.axes.at(Axis(handle)));
  return move;
}

void DrawGizmo(ViewportState &viewport, const Gizmo &gizmo,
               std::optional<Handle> lit) {
  const GfMatrix4d view = gizmo.camera.ComputeViewInverse();
  for (const HandleInfo &info : HandleTable) {
    const Handle handle = info.handle;
    const bool screen = handle == Handle::Screen;
    ToolMesh mesh = Shape(handle);
    mesh.color = Color(handle);
    if (handle == lit) {
      mesh.color = GfLerp(Lighter, mesh.color, GfVec3f(1.0F));
    }
    // The cones are on the axes of the gizmo, the circle on those of the
    // camera: it faces it.
    std::array<GfVec3d, 3> axes = gizmo.axes;
    if (screen) {
      for (std::size_t i = 0; i < 3; ++i) {
        axes.at(i) = view.TransformDir(GfVec3d::Axis(i));
      }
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
