#include "usdeed/base/tool/base.h"

#include "usdeed/ed.h"
#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

PXR_NAMESPACE_OPEN_SCOPE
TF_REGISTRY_FUNCTION(TfType) { TfType::Define<ED_NS::ToolBase>(); }
PXR_NAMESPACE_CLOSE_SCOPE

ED_NAMESPACE_OPEN_SCOPE

ToolBase::~ToolBase() = default;

ED_NAMESPACE_CLOSE_SCOPE
