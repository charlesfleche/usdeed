#pragma once

#include "usdeed/base/action/base.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/singleton.h>
#include <pxr/base/tf/type.h>

#include <concepts>
#include <map>
#include <memory>
#include <pxr/pxr.h>
#include <set>
#include <string>

ED_NAMESPACE_OPEN_SCOPE

class ActionRegistry {
public:
  static ActionRegistry &GetInstance();

  ActionBase &GetAction(const PXR_NS::TfType &type);

  void GetAllActionTypes(std::set<PXR_NS::TfType> &) const;
  std::string GetActionLabel(const PXR_NS::TfType &) const;

private:
  ED_DISABLE_COPY_AND_ASSIGN(ActionRegistry);

  ActionRegistry();
  virtual ~ActionRegistry() = default;

  std::map<PXR_NS::TfType, std::unique_ptr<ActionBase>> _actions;

  friend class PXR_NS::TfSingleton<ActionRegistry>;
};

class ActionFactoryBase : public PXR_NS::TfType::FactoryBase {
public:
  typedef std::unique_ptr<ActionBase> ActionPtr;

  virtual ActionPtr CreateNewAction() const = 0;
};

template <std::derived_from<ActionBase> T>
class ActionFactory : public ActionFactoryBase {
public:
  ActionPtr CreateNewAction() const override { return std::make_unique<T>(); }
};

template <std::derived_from<ActionBase> ActionType>
ActionFactory<ActionType>::TypedActionPtr CreateNewAction() {
  const auto &type = PXR_NS::TfType::Find<ActionType>();
  auto factory = type.template GetFactory<ActionFactory<ActionType>>();
  // TF_AXIOM(factory);
  return factory->CreateNewTypedAction();
}

ED_NAMESPACE_CLOSE_SCOPE

#define REGISTER_ACTION(ActionType)                                            \
  PXR_NAMESPACE_OPEN_SCOPE                                                     \
                                                                               \
  TF_REGISTRY_FUNCTION(TfType) {                                               \
    TfType::Define<ActionType, TfType::Bases<ED_NS::ActionBase>>()             \
        .SetFactory<ED_NS::ActionFactory<ActionType>>();                       \
  }                                                                            \
  PXR_NAMESPACE_CLOSE_SCOPE
