#pragma once

#include "usdeed/ed.h"

#include <pxr/base/tf/token.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>

ED_NAMESPACE_OPEN_SCOPE

// Values of parameters, by name. A caller gives only the ones that it wants to
// set or change.
using ParameterValues = std::map<PXR_NS::TfToken, PXR_NS::VtValue>;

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

enum class Requirement : std::uint8_t {
  Optional,
  // The default only gives the type: Prepare() or the caller gives the value.
  Required,
};

// The description of one parameter of an action.
struct Parameter final {
  PXR_NS::TfToken name{};
  // For the user.
  std::string text{};
  // The default value. Its type is the type of the parameter.
  PXR_NS::VtValue value{};
  // For a slider: a value can be outside.
  Limits soft{};
  // For all the values of the caller. Only for a number.
  Limits hard{};
  Requirement requirement = Requirement::Optional;
};
// NOLINTEND(readability-redundant-member-init)

// The values of all the parameters of a run, which the editor checked.
class Parameters final {
public:
  // `T` is the type of the default value.
  template <typename T>
  [[nodiscard]] const T &Get(const PXR_NS::TfToken &name) const {
    return _values.at(name).Get<T>();
  }

  [[nodiscard]] const PXR_NS::VtValue &
  GetValue(const PXR_NS::TfToken &name) const {
    return _values.at(name);
  }

  [[nodiscard]] bool Has(const PXR_NS::TfToken &name) const {
    return _values.contains(name);
  }

  void Set(const PXR_NS::TfToken &name, PXR_NS::VtValue value) {
    _values[name] = std::move(value);
  }

private:
  ParameterValues _values;
};

ED_NAMESPACE_CLOSE_SCOPE
