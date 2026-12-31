#include "usdeed/base/action/base.h"

#include "pxr/base/tf/registryManager.h"
#include "pxr/base/tf/type.h"
#include "usdeed/base/action/parameter.h"
#include "usdeed/ed.h"
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <algorithm>
#include <initializer_list>
#include <optional>
#include <vector>

PXR_NAMESPACE_OPEN_SCOPE
TF_REGISTRY_FUNCTION(TfType) { TfType::Define<ED_NS::ActionBase>(); }
PXR_NAMESPACE_CLOSE_SCOPE

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

ActionBase::~ActionBase() = default;

const Parameter *ActionBase::FindParameter(const TfToken &name) const {
  const auto found = std::ranges::find(_parameters, name, &Parameter::GetName);
  return found == _parameters.end() ? nullptr : &*found;
}

bool ActionBase::SetParameter(const TfToken &name, const VtValue &value) {
  const auto found = std::ranges::find(_parameters, name, &Parameter::GetName);
  if (found == _parameters.end()) {
    TF_RUNTIME_ERROR("there is no parameter %s", name.GetText());
    return false;
  }
  return found->Set(value);
}

std::optional<ActionResult>
ActionBase::NeedsInputFor(std::initializer_list<TfToken> names) const {
  for (const TfToken &name : names) {
    if (FindParameter(name)->GetValue().IsEmpty()) {
      return ActionResult{.status = ActionStatus::NeedsInput,
                          .message =
                              "there is no value for " + name.GetString()};
    }
  }
  return std::nullopt;
}

ED_NAMESPACE_CLOSE_SCOPE
