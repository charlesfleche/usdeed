#include "usdeed/base/context/state.h"

#include "usdeed/ed.h"
#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

PXR_NAMESPACE_OPEN_SCOPE
TF_REGISTRY_FUNCTION(TfType) { TfType::Define<ED_NS::ContextStateBase>(); }
PXR_NAMESPACE_CLOSE_SCOPE

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

ContextStateBase::ContextStateBase(Context &ctx) : _context(ctx) {}

auto ContextStateBase::GetContext() -> Context & { return _context; }

ED_NAMESPACE_CLOSE_SCOPE
