#include "usdeed/base/action/base.h"

#include "pxr/base/tf/registryManager.h"
#include "pxr/base/tf/type.h"
#include "usdeed/base/action/parameter.h"
#include "usdeed/ed.h"
#include <pxr/pxr.h>

#include <optional>
#include <string>
#include <vector>

PXR_NAMESPACE_OPEN_SCOPE
TF_REGISTRY_FUNCTION(TfType) { TfType::Define<ED_NS::ActionBase>(); }
PXR_NAMESPACE_CLOSE_SCOPE

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

std::vector<Parameter> ActionBase::GetParameters() const { return {}; }

void ActionBase::Prepare(Context & /*ctx*/, Parameters & /*params*/) {}

bool ActionBase::CanExecute(Context & /*ctx*/) const { return true; }

std::string ActionBase::GetQuestion(Context & /*ctx*/) const { return {}; }

bool ActionBase::CanUpdate() const { return true; }

std::optional<ActionResult>
ActionBase::Update(Context & /*ctx*/, const Parameters & /*params*/) const {
  return std::nullopt;
}

ED_NAMESPACE_CLOSE_SCOPE
