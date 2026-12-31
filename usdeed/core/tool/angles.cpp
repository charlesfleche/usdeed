#include "usdeed/core/tool/angles.h"

#include "usdeed/ed.h"

#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/rotation.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/pxr.h>
#include <pxr/usd/usdGeom/xformCommonAPI.h>

#include <array>
#include <cmath>
#include <cstddef>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

GfVec3d ToAngles(const GfMatrix4d &rotation,
                 UsdGeomXformCommonAPI::RotationOrder order,
                 const GfVec3d &near) {
  // The axes of each order, from the first that applies to the last.
  constexpr std::array<std::array<std::size_t, 3>, 6> Axes{
      {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}}};
  const auto [first, middle, last] = Axes.at(order);
  // Gf takes the axes from the last to the first.
  const GfVec3d got = rotation.ExtractRotation().Decompose(
      GfVec3d::Axis(last), GfVec3d::Axis(middle), GfVec3d::Axis(first));
  GfVec3d one(0.0);
  one[last] = got[0];
  one[middle] = got[1];
  one[first] = got[2];
  constexpr double HalfTurn = 180.0;
  GfVec3d other = one;
  other[first] += HalfTurn;
  other[middle] = HalfTurn - one[middle];
  other[last] += HalfTurn;
  for (GfVec3d *angles : {&one, &other}) {
    for (std::size_t i = 0; i < 3; ++i) {
      // Keeps the sign of half a turn.
      (*angles)[i] =
          near[i] + std::remainder((*angles)[i] - near[i], 2 * HalfTurn);
    }
  }
  return (one - near).GetLengthSq() <= (other - near).GetLengthSq() ? one
                                                                    : other;
}

ED_NAMESPACE_CLOSE_SCOPE
