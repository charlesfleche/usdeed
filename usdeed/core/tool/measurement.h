#pragma once

// What the Measure tool computes, apart from its panel and its mouse: a test
// needs no window for it.

#include "usdeed/core/context/viewport.h"
#include "usdeed/ed.h"

#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/quatd.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/pxr.h>
#include <pxr/usd/usd/common.h>

#include <optional>
#include <string>

ED_NAMESPACE_OPEN_SCOPE

// The point under the mouse: on the surface that the pick of the scene finds.
// Over empty space, on the plane that faces the camera through `through`.
[[nodiscard]] PXR_NS::GfVec3d PointUnderMouse(const ViewportState &viewport,
                                              const PXR_NS::GfVec3d &through);

struct LineRotation final {
  PXR_NS::GfQuatd quat;
  // Around X, then Y, then Z, the order of UsdGeomXformCommonAPI.
  PXR_NS::GfVec3d degrees;
};

// The shortest rotation from the +X axis of the world to `line`. A line along
// -X has many: this one turns around `upAxis`, which must be across X. Nothing
// for a line without length, which has no direction.
[[nodiscard]] std::optional<LineRotation>
RotationFromX(const PXR_NS::GfVec3d &line, const PXR_NS::GfVec3d &upAxis);

// In meters when the stage says what its unit is. If not, in scene units,
// without "m": OpenUSD then assumes centimeters, which nobody chose.
[[nodiscard]] std::string DistanceText(double distance,
                                       const PXR_NS::UsdStageWeakPtr &stage);

// The line, as a quad that faces the camera and is `LineWidth` pixels wide.
// Hydra has curves, but their width is in units of the scene, or one pixel.
[[nodiscard]] ToolMesh LineMesh(const PXR_NS::GfVec3d &first,
                                const PXR_NS::GfVec3d &second,
                                const PXR_NS::GfFrustum &camera,
                                int imageHeight);

inline constexpr double LineWidth = 2.0;

ED_NAMESPACE_CLOSE_SCOPE
