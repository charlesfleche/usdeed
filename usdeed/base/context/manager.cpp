#include "usdeed/base/context/manager.h"
#include "usdeed/base/context/context.h"

#include <pxr/base/tf/instantiateSingleton.h>

PXR_NAMESPACE_OPEN_SCOPE
TF_INSTANTIATE_SINGLETON(ED_NS::ContextManager);
PXR_NAMESPACE_CLOSE_SCOPE

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

ContextManager::ContextManager() {
  TfSingleton<ContextManager>::SetInstanceConstructed(*this);
}

ContextManager &ContextManager::GetInstance() {
  return TfSingleton<ContextManager>::GetInstance();
}

Context &ContextManager::GetCurrentContext() {
  if (!_current) {
    _current = std::make_unique<Context>();
  }
  return *_current;
}

void ContextManager::SetNextContext(ContextPtr ctx) { _next = std::move(ctx); }

void ContextManager::UpdateCurrentContextIfNeeded() {
  if (_next) {
    _current = std::move(_next);
  }
}

ED_NAMESPACE_CLOSE_SCOPE
