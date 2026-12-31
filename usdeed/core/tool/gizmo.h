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
// plane of the screen. HandleTable says what each one is.
enum class Handle : std::uint8_t { X, Y, Z, Screen };

// The axis of a handle that is on none of the three: it turns with the camera.
inline constexpr std::size_t NoAxis = 3;

struct HandleInfo final {
  Handle handle;
  // Of its mesh.
  const char *name;
  // 0 to 2, or NoAxis.
  std::size_t axis;
};

// All the handles, in the order of the pick: at the same distance from the
// mouse, the last one wins.
inline constexpr std::array<HandleInfo, 4> HandleTable{{
    {.handle = Handle::X, .name = "X", .axis = 0},
    {.handle = Handle::Y, .name = "Y", .axis = 1},
    {.handle = Handle::Z, .name = "Z", .axis = 2},
    {.handle = Handle::Screen, .name = "Screen", .axis = NoAxis},
}};

[[nodiscard]] constexpr const HandleInfo &InfoOf(Handle handle) {
  return *std::ranges::find(HandleTable, handle, &HandleInfo::handle);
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

// Gives the meshes of the gizmo to the viewport, with `lit` in a lighter color.
// Call it in each frame: a move of the gizmo only changes their matrices.
void DrawGizmo(ViewportState &viewport, const Gizmo &gizmo,
               std::optional<Handle> lit);

ED_NAMESPACE_CLOSE_SCOPE
