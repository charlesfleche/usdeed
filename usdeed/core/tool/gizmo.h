#pragma once

// The gizmo of the Transform tool: the handles that the user drags. Here is
// what it computes, apart from its panel and its mouse: a test needs no window
// for it.

#include "usdeed/core/context/viewport.h"
#include "usdeed/ed.h"

#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/vec2d.h>
#include <pxr/base/gf/vec2i.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/pxr.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

ED_NAMESPACE_OPEN_SCOPE

// The move handles: a cone for each axis, and the circle that moves in the
// plane of the screen. Then the rotate handles: half a ring around each axis,
// and the outer ring, which rotates around the view direction. Then the scale
// handles: a line with a box for each axis. HandleTable says what each one is.
enum class Handle : std::uint8_t {
  X,
  Y,
  Z,
  Screen,
  RotateX,
  RotateY,
  RotateZ,
  RotateView,
  ScaleX,
  ScaleY,
  ScaleZ
};

enum class HandleKind : std::uint8_t { Move, Rotate, Scale };

// The axis of a handle that is on none of the three: it turns with the camera.
inline constexpr std::size_t NoAxis = 3;

struct HandleInfo final {
  Handle handle;
  // Of its mesh.
  const char *name;
  HandleKind kind;
  // 0 to 2, or NoAxis.
  std::size_t axis;
};

// All the handles. At the same distance from the mouse, the last one wins: a
// ring seen from its side crosses the center circle, and lies on the line of a
// scale handle.
inline constexpr std::array<HandleInfo, 11> HandleTable{{
    {.handle = Handle::RotateView,
     .name = "RotateView",
     .kind = HandleKind::Rotate,
     .axis = NoAxis},
    {.handle = Handle::RotateX,
     .name = "RotateX",
     .kind = HandleKind::Rotate,
     .axis = 0},
    {.handle = Handle::RotateY,
     .name = "RotateY",
     .kind = HandleKind::Rotate,
     .axis = 1},
    {.handle = Handle::RotateZ,
     .name = "RotateZ",
     .kind = HandleKind::Rotate,
     .axis = 2},
    {.handle = Handle::ScaleX,
     .name = "ScaleX",
     .kind = HandleKind::Scale,
     .axis = 0},
    {.handle = Handle::ScaleY,
     .name = "ScaleY",
     .kind = HandleKind::Scale,
     .axis = 1},
    {.handle = Handle::ScaleZ,
     .name = "ScaleZ",
     .kind = HandleKind::Scale,
     .axis = 2},
    {.handle = Handle::X, .name = "X", .kind = HandleKind::Move, .axis = 0},
    {.handle = Handle::Y, .name = "Y", .kind = HandleKind::Move, .axis = 1},
    {.handle = Handle::Z, .name = "Z", .kind = HandleKind::Move, .axis = 2},
    {.handle = Handle::Screen,
     .name = "Screen",
     .kind = HandleKind::Move,
     .axis = NoAxis},
}};

[[nodiscard]] constexpr const HandleInfo &InfoOf(Handle handle) {
  return *std::ranges::find(HandleTable, handle, &HandleInfo::handle);
}

[[nodiscard]] constexpr bool IsRotation(Handle handle) {
  return InfoOf(handle).kind == HandleKind::Rotate;
}

[[nodiscard]] constexpr bool IsScale(Handle handle) {
  return InfoOf(handle).kind == HandleKind::Scale;
}

// A gizmo in the view of a camera.
struct Gizmo final {
  // In the world.
  PXR_NS::GfVec3d center{0.0};
  // Of length 1, not always at right angles.
  std::array<PXR_NS::GfVec3d, 3> axes{};
  PXR_NS::GfFrustum camera;
  // Of the image, in pixels.
  PXR_NS::GfVec2i size{0, 0};
  // The length, in the world, of the unit of its shapes: 75 pixels at its
  // center, at any distance.
  double unit = 1.0;
};

// Nothing when the center is not in front of the camera.
[[nodiscard]] std::optional<Gizmo>
MakeGizmo(const PXR_NS::GfVec3d &center,
          const std::array<PXR_NS::GfVec3d, 3> &axes,
          const PXR_NS::GfFrustum &camera, const PXR_NS::GfVec2i &size);

// An axis that points to the camera has no handle: on the screen it is a point,
// and a small move of the mouse would be a long one along the axis.
[[nodiscard]] bool IsShown(const Gizmo &gizmo, Handle handle);

// The point of a ring at `angle`, in radians. The half ring of an axis goes
// from -pi/2 to pi/2, and 0 is its point nearest to the eye: it turns with the
// camera and with the axes. The angle grows as a positive rotation does. The
// outer ring goes from 0 to 2 pi, from the right of the screen.
[[nodiscard]] PXR_NS::GfVec3d RingPoint(const Gizmo &gizmo, Handle ring,
                                        double angle);

// The handle under the mouse, at most some pixels from its shape. `mouse` goes
// from -1 to 1, with y up.
[[nodiscard]] std::optional<Handle> HandleAt(const Gizmo &gizmo,
                                             const PXR_NS::GfVec2d &mouse);

// The `move` of the action Transform, a distance along each axis of the gizmo,
// for a drag of `handle` from `press` to `mouse`. `gizmo` is the one of the
// press. Nothing when the mouse is past the point where the axis goes to on the
// screen: no point of the axis is under it. Nothing also near this point, where
// the move would be very far.
[[nodiscard]] std::optional<PXR_NS::GfVec3d>
DragMove(const Gizmo &gizmo, Handle handle, const PXR_NS::GfVec2d &press,
         const PXR_NS::GfVec2d &mouse);

// The `scale` of the action Transform, a factor along each axis, for a drag of
// a scale handle from `press`, on this handle, to `mouse`. It is the distance
// of the mouse from the center along the axis, divided by the one of the press.
// It stops at MinTransformScale, also past the center. Nothing as for
// DragMove().
[[nodiscard]] std::optional<PXR_NS::GfVec3d>
DragScale(const Gizmo &gizmo, Handle handle, const PXR_NS::GfVec2d &press,
          const PXR_NS::GfVec2d &mouse);

// The degrees that the mouse turns a ring, from `from` to `until`: its turn
// around the center of the gizmo, positive as the rotation of the ring. Add the
// steps of a drag: they can make more than one turn, but each step is less than
// half a turn. A ring of an axis seen from its side is a line through the
// center, which the mouse cannot turn around: there, a move along this line by
// the radius of the ring is one radian.
[[nodiscard]] double DragTurn(const Gizmo &gizmo, Handle ring,
                              const PXR_NS::GfVec2d &from,
                              const PXR_NS::GfVec2d &until);

// The `rotate` of the action Transform for a turn of `degrees` of a ring.
[[nodiscard]] PXR_NS::GfVec3d DragRotate(const Gizmo &gizmo, Handle ring,
                                         double degrees);

// Gives the meshes of the gizmo to the viewport, with `lit` in a lighter color.
// Call it in each frame: a move of the gizmo only changes their matrices.
// `scale` is the one of the current drag: each box is at this factor of its
// distance from the center.
void DrawGizmo(ViewportState &viewport, const Gizmo &gizmo,
               std::optional<Handle> lit,
               const PXR_NS::GfVec3d &scale = PXR_NS::GfVec3d(1.0));

ED_NAMESPACE_CLOSE_SCOPE
