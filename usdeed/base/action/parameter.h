#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <optional>
#include <string>

ED_NAMESPACE_OPEN_SCOPE

// The initializers are not redundant: without them, clang warns for each member
// that a designated initializer does not name.
// NOLINTBEGIN(readability-redundant-member-init)

// The range of a number. A side without a value has no limit. They are compared
// as double: a limit must be exact in the type of the value. A float of 0.1f is
// more than a maximum of 0.1.
struct Limits final {
  std::optional<double> min{};
  std::optional<double> max{};
};

// What makes a Parameter.
struct ParameterDescription final {
  PXR_NS::TfToken name{};
  // For the user.
  std::string text{};
  // Only needed without a value: else it is the type of the value.
  PXR_NS::TfType type{};
  // The default. Empty: not set.
  PXR_NS::VtValue value{};
  // For a slider: a value can be outside.
  Limits soft{};
  // For all the values. Only for a number.
  Limits hard{};
};
// NOLINTEND(readability-redundant-member-init)

// One parameter of an action, with its value. The type never changes, and the
// value is always valid: only Set() changes it.
class Parameter final {
public:
  // A wrong default is refused, as in Set().
  ED_BASE_API explicit Parameter(ParameterDescription description);

  [[nodiscard]] const PXR_NS::TfToken &GetName() const {
    return _description.name;
  }
  [[nodiscard]] const std::string &GetText() const { return _description.text; }
  [[nodiscard]] const PXR_NS::TfType &GetType() const {
    return _description.type;
  }
  // Empty when not set.
  [[nodiscard]] const PXR_NS::VtValue &GetValue() const {
    return _description.value;
  }
  [[nodiscard]] const Limits &GetSoftLimits() const {
    return _description.soft;
  }
  [[nodiscard]] const Limits &GetHardLimits() const {
    return _description.hard;
  }

  // False, with an error, when `value` is refused: the value stays. It refuses
  // a wrong type, a value outside of the hard limits, and a NaN. An empty value
  // is always right.
  ED_BASE_API bool Set(const PXR_NS::VtValue &value);

private:
  // Why Set() would refuse `value`, or nothing.
  [[nodiscard]] std::string WhyNot(const PXR_NS::VtValue &value) const;

  ParameterDescription _description;
};

ED_NAMESPACE_CLOSE_SCOPE
