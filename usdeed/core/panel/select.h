#pragma once

#include "usdeed/ed.h"

#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>

ED_NAMESPACE_OPEN_SCOPE

class Context;

// A click of the user on a prim, or on nothing with an empty path. It runs the
// Select action: the click selects the prim, and Ctrl and the click adds or
// removes it.
void SelectClicked(Context &ctx, const PXR_NS::SdfPath &path);

ED_NAMESPACE_CLOSE_SCOPE
