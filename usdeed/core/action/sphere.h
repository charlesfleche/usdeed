#pragma once

#include "usdeed/ed.h"
#include <pxr/pxr.h>

#include <pxr/base/tf/staticData.h>
#include <pxr/base/tf/staticTokens.h>
#include <pxr/base/tf/token.h>

ED_NAMESPACE_OPEN_SCOPE

// The macro of OpenUSD writes these names without their namespace.
using PXR_NS::TfStaticData;
using PXR_NS::TfToken;

// The names of the parameters of the sphere actions:
// - radius (double), of both,
// - position (GfVec3d), of Add Sphere, random by default,
// - number (int) and seed (int) of Add Many Spheres. The seed gives the random
//   positions: it is random by default, and with the same seed a larger number
//   keeps the spheres of a smaller one in place.
// The macro of OpenUSD declares a global object with public members.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables,misc-non-private-member-variables-in-classes)
TF_DECLARE_PUBLIC_TOKENS(SphereTokens, (radius)(position)(number)(seed));
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables,misc-non-private-member-variables-in-classes)

ED_NAMESPACE_CLOSE_SCOPE
