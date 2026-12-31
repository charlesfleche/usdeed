#include "usdeed/core/panel/numbers.h"

#include "usdeed/ed.h"

#include <pxr/base/gf/vec3d.h>
#include <pxr/pxr.h>

#include <initializer_list>
#include <iomanip>
#include <ios>
#include <sstream>
#include <string>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

std::string NumbersText(std::initializer_list<double> values) {
  std::ostringstream text;
  text << std::fixed << std::setprecision(4);
  const char *separator = "";
  for (const double value : values) {
    text << separator << value;
    separator = " ";
  }
  return text.str();
}

std::string NumbersText(const GfVec3d &vector) {
  return NumbersText({vector[0], vector[1], vector[2]});
}

ED_NAMESPACE_CLOSE_SCOPE
