#pragma once

#include "usdeed/base/context/state.h"

#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/type.h>

#include <concepts>
#include <memory>

ED_NAMESPACE_OPEN_SCOPE

class ContextStateFactoryBase : public PXR_NS::TfType::FactoryBase {
public:
  typedef std::unique_ptr<ContextStateBase> ContextStatePtr;

  virtual ContextStatePtr CreateNewContextState(Context &) const = 0;
};

template <std::derived_from<ContextStateBase> ContextStateType>
class ContextStateFactory : public ContextStateFactoryBase {
public:
  ContextStatePtr CreateNewContextState(Context &ctx) const override {
    return std::make_unique<ContextStateType>(ctx);
  }
};

ED_NAMESPACE_CLOSE_SCOPE

#define REGISTER_CONTEXT_STATE(ContextStateType)                               \
  PXR_NAMESPACE_OPEN_SCOPE                                                     \
  TF_REGISTRY_FUNCTION(TfType) {                                               \
    TfType::Define<ContextStateType, TfType::Bases<ED_NS::ContextStateBase>>() \
        .SetFactory<ED_NS::ContextStateFactory<ContextStateType>>();           \
  }                                                                            \
  PXR_NAMESPACE_CLOSE_SCOPE
