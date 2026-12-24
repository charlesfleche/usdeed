#include "usdeed/base/command/base.h"

#include "pxr/base/tf/registryManager.h"
#include "pxr/base/tf/type.h"
#include "usdeed/ed.h"
#include <pxr/pxr.h>
#include <string>
#include <utility>

PXR_NAMESPACE_OPEN_SCOPE
TF_REGISTRY_FUNCTION(TfType) { TfType::Define<ED_NS::CommandBase>(); }
PXR_NAMESPACE_CLOSE_SCOPE

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

const std::string &CommandBase::GetText() const { return _text; }

void CommandBase::SetText(std::string &&text) { _text = std::move(text); }

bool CommandBase::IsObsolete() const { return _obsolete; }

void CommandBase::SetObsolete() { _obsolete = true; }

ED_NAMESPACE_CLOSE_SCOPE
