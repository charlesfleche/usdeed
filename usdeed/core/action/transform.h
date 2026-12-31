#pragma once

#include "usdeed/ed.h"
#include <pxr/pxr.h>

#include <pxr/base/gf/vec3d.h>
#include <pxr/base/tf/staticData.h>
#include <pxr/base/tf/staticTokens.h>
#include <pxr/base/tf/token.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/common.h>

#include <array>
#include <optional>

ED_NAMESPACE_OPEN_SCOPE

// The macro of OpenUSD writes these names without their namespace.
using PXR_NS::TfStaticData;
using PXR_NS::TfToken;

// The names of the parameters of the action Transform, which moves, rotates,
// and scales prims:
// - paths (SdfPathVector): the prims. By default, the selected ones.
// - move (GfVec3d): a distance along each axis, in scene units.
// - rotate (GfVec3d): a rotation vector. Its direction is the axis of the
//   rotation, and its length is the angle in degrees.
// - scale (GfVec3d): a factor along each axis of each prim.
// The axes of move and rotate are those of the prim when there is one prim, and
// those of the world when there are several.
// The macro of OpenUSD declares a global object with public members.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables,misc-non-private-member-variables-in-classes)
TF_DECLARE_PUBLIC_TOKENS(TransformTokens, (paths)(move)(rotate)(scale));
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables,misc-non-private-member-variables-in-classes)

// The smallest factor of `scale`: after a scale of zero, no later scale brings
// the shape back.
inline constexpr double MinTransformScale = 0.001;

// What the action edits when it takes the selected prims, as they are now. The
// Transform tool puts its gizmo there.
struct TransformTarget final {
  // The selected prims that the action can edit.
  PXR_NS::SdfPathVector prims;
  // In the world: the center, and the axes of move and rotate.
  PXR_NS::GfVec3d center{0.0};
  std::array<PXR_NS::GfVec3d, 3> axes{};
  // The values of the first prim, as UsdGeomXformCommonAPI reads them.
  PXR_NS::GfVec3d translate{0.0};
  PXR_NS::GfVec3d rotate{0.0};
  PXR_NS::GfVec3d scale{1.0};
};

// Nothing without a prim to edit. An animated prim is one: only the edit
// refuses it, with the reason.
[[nodiscard]] std::optional<TransformTarget>
ReadTransformTarget(const PXR_NS::UsdStageWeakPtr &stage);

ED_NAMESPACE_CLOSE_SCOPE
