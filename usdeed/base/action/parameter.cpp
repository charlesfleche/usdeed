#include "usdeed/base/action/parameter.h"

#include "usdeed/ed.h"
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <string>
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
  const VtValue value = std::exchange(_description.value, VtValue());
  if (_description.type.IsUnknown() && !value.IsEmpty()) {
    _description.type = value.GetType();
  }
  Set(value);
}

std::string Parameter::WhyNot(const VtValue &value) const {
  if (value.IsEmpty()) {
    return {};
  }
  const std::string &name = GetName().GetString();
  if (value.GetType() != GetType()) {
    return name + " is a " + GetType().GetTypeName() + ", not a " +
           value.GetTypeName();
  }
  // Only a NaN is not equal to itself, also in a vector. This does not find one
  // in a VtArray, which is equal to its copy without a look at its values. An
  // undo cannot check a NaN, so it would be refused.
  // cppcheck-suppress duplicateExpression
  // NOLINTNEXTLINE(misc-redundant-expression)
  if (value != value) {
    return name + " is not a number";
  }
  if (!IsWithin(value, GetHardLimits())) {
    return name + " is out of range";
  }
  return {};
}

bool Parameter::Set(const VtValue &value) {
  const std::string why = WhyNot(value);
  if (!why.empty()) {
    TF_RUNTIME_ERROR("%s", why.c_str());
    return false;
  }
  _description.value = value;
  return true;
}

ED_NAMESPACE_CLOSE_SCOPE
