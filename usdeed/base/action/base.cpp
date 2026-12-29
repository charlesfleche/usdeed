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
#include <optional>
#include <string>
#include <vector>

PXR_NAMESPACE_OPEN_SCOPE
TF_REGISTRY_FUNCTION(TfType) { TfType::Define<ED_NS::ActionBase>(); }
PXR_NAMESPACE_CLOSE_SCOPE

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

const Parameter *ActionBase::FindParameter(const TfToken &name) const {
  const auto found = std::ranges::find(_parameters, name, &Parameter::GetName);
  return found == _parameters.end() ? nullptr : &*found;
}

std::string ActionBase::WhyNotSet(const TfToken &name,
                                  const VtValue &value) const {
  const Parameter *parameter = FindParameter(name);
  return parameter == nullptr ? "there is no parameter " + name.GetString()
                              : parameter->WhyNot(value);
}

bool ActionBase::SetParameter(const TfToken &name, const VtValue &value) {
  const auto found = std::ranges::find(_parameters, name, &Parameter::GetName);
  if (found == _parameters.end()) {
    TF_RUNTIME_ERROR("there is no parameter %s", name.GetText());
    return false;
  }
  return found->Set(value);
}

bool ActionBase::NeedsValue(Context & /*ctx*/,
                            const Parameter &parameter) const {
  return parameter.GetRequirement() == Requirement::Required &&
         parameter.GetValue().IsEmpty();
}

std::string ActionBase::GetQuestion(Context & /*ctx*/) const { return {}; }

bool ActionBase::CanUpdate() const { return true; }

std::optional<ActionResult> ActionBase::Update(Context & /*ctx*/) const {
  return std::nullopt;
}

ED_NAMESPACE_CLOSE_SCOPE
