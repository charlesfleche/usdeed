#pragma once

// The three angles of a rotation, for the Transform action and the Measure
// tool.

#include "usdeed/ed.h"

#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/pxr.h>
#include <pxr/usd/usdGeom/xformCommonAPI.h>

ED_NAMESPACE_OPEN_SCOPE

// The angles of a rotation matrix, in degrees around X, Y and Z, applied in
// `order`. Two sets of angles, and whole turns, give the same rotation: these
// are the ones closest to `near`. So a small rotation changes the values a
// little, and near zero they are the small turns.
[[nodiscard]] PXR_NS::GfVec3d
ToAngles(const PXR_NS::GfMatrix4d &rotation,
         PXR_NS::UsdGeomXformCommonAPI::RotationOrder order,
         const PXR_NS::GfVec3d &near);

ED_NAMESPACE_CLOSE_SCOPE
