#include "usdeed/base/context/notice.h"

#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/type.h>

PXR_NAMESPACE_OPEN_SCOPE
TF_REGISTRY_FUNCTION(TfType) {
  TfType::Define<ED_NS::ContextNotice, TfType::Bases<ED_NS::BaseNotice>>();
}
PXR_NAMESPACE_CLOSE_SCOPE

ED_NAMESPACE_OPEN_SCOPE

ContextNotice::ContextNotice(Context &ctx) : BaseNotice(), _ctx(ctx) {}

Context &ContextNotice::GetContext() const { return _ctx; }

ED_NAMESPACE_CLOSE_SCOPE
