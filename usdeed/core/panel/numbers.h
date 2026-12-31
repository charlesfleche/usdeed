#pragma once

// Numbers as text, for the panels.

#include "usdeed/ed.h"

#include <pxr/base/gf/vec3d.h>
#include <pxr/pxr.h>

#include <initializer_list>
#include <string>

ED_NAMESPACE_OPEN_SCOPE

// The values with 4 decimals, separated by spaces.
[[nodiscard]] std::string NumbersText(std::initializer_list<double> values);
[[nodiscard]] std::string NumbersText(const PXR_NS::GfVec3d &vector);

ED_NAMESPACE_CLOSE_SCOPE
