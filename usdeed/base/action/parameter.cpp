#include "usdeed/base/action/parameter.h"

#include "usdeed/ed.h"
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

// A NaN is not within any limit.
[[nodiscard]] bool IsWithin(const VtValue &value, const Limits &limits) {
  if (!limits.min && !limits.max) {
    return true;
  }
  const VtValue number = VtValue::Cast<double>(value);
  if (number.IsEmpty()) {
    return false;
  }
  const auto got = number.UncheckedGet<double>();
  return (!limits.min || got >= *limits.min) &&
         (!limits.max || got <= *limits.max);
}

} // namespace

Parameter::Parameter(ParameterDescription description)
    : _description(std::move(description)) {
  const VtValue given = std::exchange(_description.defaultValue, VtValue());
  if (_description.type.IsUnknown() && !given.IsEmpty()) {
    _description.type = given.GetType();
  }
  // Checked as any other value, then kept as the default.
  if (Set(given)) {
    _description.defaultValue = std::exchange(_value, VtValue());
  }
}

bool Parameter::Set(const VtValue &value) {
  if (!value.IsEmpty()) {
    const char *name = GetName().GetText();
    if (value.GetType() != GetType()) {
      TF_RUNTIME_ERROR("%s is a %s, not a %s", name,
                       GetType().GetTypeName().c_str(),
                       value.GetTypeName().c_str());
      return false;
    }
    // Only a NaN is not equal to itself, also in a vector. This does not find
    // one in a VtArray, which is equal to its copy without a look at its
    // values. An undo cannot check a NaN, so it would be refused.
    // cppcheck-suppress duplicateExpression
    // NOLINTNEXTLINE(misc-redundant-expression)
    if (value != value) {
      TF_RUNTIME_ERROR("%s is not a number", name);
      return false;
    }
    if (!IsWithin(value, GetHardLimits())) {
      TF_RUNTIME_ERROR("%s is out of range", name);
      return false;
    }
  }
  _value = value;
  return true;
}

ED_NAMESPACE_CLOSE_SCOPE
