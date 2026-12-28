#pragma once

#include "usdeed/ed.h"
#include <pxr/pxr.h>

#include <pxr/base/tf/staticData.h>
#include <pxr/base/tf/staticTokens.h>
#include <pxr/base/tf/token.h>

#include <cstdint>

ED_NAMESPACE_OPEN_SCOPE

// The macro of OpenUSD writes these names without their namespace.
using PXR_NS::TfStaticData;
using PXR_NS::TfToken;

// The names of the parameters of the Activate action:
// - paths (SdfPathVector), the prims, the selected ones by default,
// - operation (ActivateOperation), Activate by default.
// The macro of OpenUSD declares a global object with public members.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables,misc-non-private-member-variables-in-classes)
TF_DECLARE_PUBLIC_TOKENS(ActivateTokens, (paths)(operation));
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables,misc-non-private-member-variables-in-classes)

// What Activate does with its prims.
enum class ActivateOperation : std::uint8_t {
  Activate,
  Deactivate,
  // Each prim changes: an active one is deactivated, the others are activated.
  Toggle,
};

ED_NAMESPACE_CLOSE_SCOPE
