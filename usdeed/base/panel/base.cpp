#include "usdeed/base/panel/base.h"

#include "pxr/base/tf/registryManager.h"
#include "pxr/base/tf/type.h"
#include "usdeed/ed.h"
#include <pxr/pxr.h>

PXR_NAMESPACE_OPEN_SCOPE
TF_REGISTRY_FUNCTION(TfType) { TfType::Define<ED_NS::PanelBase>(); }
PXR_NAMESPACE_CLOSE_SCOPE
