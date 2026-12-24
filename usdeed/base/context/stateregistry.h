#pragma once

#include "usdeed/base/api.h"
#include "usdeed/base/context/state.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <concepts>
#include <memory>

ED_NAMESPACE_OPEN_SCOPE

class ED_BASE_API ContextStateFactoryBase : public PXR_NS::TfType::FactoryBase {
public:
  using ContextStatePtr = std::unique_ptr<ContextStateBase>;

  [[nodiscard]] virtual auto CreateNewContextState(Context &) const
      -> ContextStatePtr = 0;
};

template <std::derived_from<ContextStateBase> ContextStateType>
class ContextStateFactory final : public ContextStateFactoryBase {
public:
  [[nodiscard]] auto CreateNewContextState(Context &ctx) const
      -> ContextStatePtr override {
    return std::make_unique<ContextStateType>(ctx);
  }
};

ED_NAMESPACE_CLOSE_SCOPE

// NOLINTBEGIN(bugprone-macro-parentheses): a type name in parentheses does not
// compile.
#define REGISTER_CONTEXT_STATE(ContextStateType)                               \
  PXR_NAMESPACE_OPEN_SCOPE                                                     \
  TF_REGISTRY_FUNCTION(TfType) {                                               \
    TfType::Define<ContextStateType, TfType::Bases<ED_NS::ContextStateBase>>() \
        .SetFactory<ED_NS::ContextStateFactory<ContextStateType>>();           \
  }                                                                            \
  PXR_NAMESPACE_CLOSE_SCOPE
// NOLINTEND(bugprone-macro-parentheses)
