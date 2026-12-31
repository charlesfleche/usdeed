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

// The names of the parameters of the Set Active Tool action:
// - tool (TfToken), the name of the TfType of the tool, or empty for no tool.
//   It has no default: without it, the action fails.
// The macro of OpenUSD declares a global object with public members.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables,misc-non-private-member-variables-in-classes)
TF_DECLARE_PUBLIC_TOKENS(SetActiveToolTokens, (tool));
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables,misc-non-private-member-variables-in-classes)

ED_NAMESPACE_CLOSE_SCOPE
