#include "usdeed/base/notice/base.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/notice.h>
#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

PXR_NAMESPACE_OPEN_SCOPE
TF_REGISTRY_FUNCTION(TfType) {
  TfType::Define<ED_NS::BaseNotice, TfType::Bases<TfNotice>>();
}
PXR_NAMESPACE_CLOSE_SCOPE
