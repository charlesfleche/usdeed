#pragma once

#include "usdeed/base/api.h"
#include "usdeed/base/context/state.h"
#include "usdeed/base/context/stateregistry.h"
#include "usdeed/ed.h"

#include <cstdint>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <cassert>
#include <concepts>
#include <map>
#include <memory>

ED_NAMESPACE_OPEN_SCOPE

class Context final {
public:
  ED_BASE_API Context();
  ~Context() = default;

  [[nodiscard]] ED_BASE_API uint64_t GetId() const;

  template <std::derived_from<ContextStateBase> ContextStateType>
  [[nodiscard]] ContextStateType &Get() {
    auto &type = PXR_NS::TfType::Find<ContextStateType>();
    if (!_states.contains(type)) {
      auto factory = type.template GetFactory<ContextStateFactoryBase>();
      assert(factory); // TODO: use TF_AXIOM
      _states[type] = factory->CreateNewContextState(*this);
    }
    auto ptr = dynamic_cast<ContextStateType *>(_states[type].get());
    assert(ptr); // TODO: TF_AXIOM(ptr);
    return *ptr;
  }

  template <std::derived_from<ContextStateBase> ContextStateType>
  [[nodiscard]] const ContextStateType &Get() const {
    auto &type = PXR_NS::TfType::Find<ContextStateType>();
    auto iter = _states.find(type);
    assert(iter != _states.end()); // TODO: use TF_AXIOM
    auto *ptr = dynamic_cast<const ContextStateType *>(iter->second.get());
    assert(ptr); // TODO: TF_AXIOM(ptr);
    return *ptr;
  }

private:
  ED_DISABLE_COPY_AND_ASSIGN(Context);

  const uint64_t _id;
  std::map<PXR_NS::TfType, std::unique_ptr<ContextStateBase>> _states;
};

ED_NAMESPACE_CLOSE_SCOPE
