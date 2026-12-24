#include "usdeed/base/context/notice.h"

#include "usdeed/base/context/context.h"
#include "usdeed/base/notice/base.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

PXR_NAMESPACE_OPEN_SCOPE
TF_REGISTRY_FUNCTION(TfType) {
  TfType::Define<ED_NS::ContextNotice, TfType::Bases<ED_NS::BaseNotice>>();
}
PXR_NAMESPACE_CLOSE_SCOPE

ED_NAMESPACE_OPEN_SCOPE

ContextNotice::ContextNotice(Context &ctx) : _ctx(ctx) {}

auto ContextNotice::GetContext() const -> Context & { return _ctx; }

ED_NAMESPACE_CLOSE_SCOPE
