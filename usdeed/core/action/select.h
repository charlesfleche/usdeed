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

// The names of the parameters of the Select action:
// - paths (SdfPathVector), the prims: without them, only Clear does anything,
// - operation (SelectOperation), Replace by default.
// The macro of OpenUSD declares a global object with public members.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables,misc-non-private-member-variables-in-classes)
TF_DECLARE_PUBLIC_TOKENS(SelectTokens, (paths)(operation));
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables,misc-non-private-member-variables-in-classes)

// What Select does with its prims.
enum class SelectOperation : std::uint8_t {
  // They are the selection.
  Replace,
  Add,
  Remove,
  // The selection is empty: the prims do not count.
  Clear,
};

ED_NAMESPACE_CLOSE_SCOPE
