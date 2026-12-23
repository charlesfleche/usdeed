#pragma once

#include "usdeed/base/context/state.h"
#include "usdeed/base/context/stateregistry.h"

#include <cstdint>
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/type.h>

#include <concepts>
#include <map>
#include <memory>

ED_NAMESPACE_OPEN_SCOPE

class Context {
public:
  Context();
  ~Context() = default;

  uint64_t GetId() const;

  template <std::derived_from<ContextStateBase> ContextStateType>
  ContextStateType &Get() {
    // TF_AXIOM uses unqualified pxr names.
    PXR_NAMESPACE_USING_DIRECTIVE
    auto &type = PXR_NS::TfType::Find<ContextStateType>();
    if (!_states.contains(type)) {
      auto factory = type.template GetFactory<ContextStateFactoryBase>();
      TF_AXIOM(factory);
      _states[type] = factory->CreateNewContextState(*this);
    }
    auto ptr = dynamic_cast<ContextStateType *>(_states[type].get());
    TF_AXIOM(ptr);
    return *ptr;
  }

  template <std::derived_from<ContextStateBase> ContextStateType>
  const ContextStateType &Get() const {
    PXR_NAMESPACE_USING_DIRECTIVE
    auto &type = PXR_NS::TfType::Find<ContextStateType>();
    auto it = _states.find(type);
    TF_AXIOM(it != _states.end());
    auto *ptr = dynamic_cast<const ContextStateType *>(it->second.get());
    TF_AXIOM(ptr);
    return *ptr;
  }

private:
  ED_DISABLE_COPY_AND_ASSIGN(Context);

  const uint64_t _id;
  std::map<PXR_NS::TfType, std::unique_ptr<ContextStateBase>> _states;
};

ED_NAMESPACE_CLOSE_SCOPE
