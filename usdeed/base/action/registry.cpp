#include "usdeed/base/action/registry.h"

#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/instantiateSingleton.h>
#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/singleton.h>

#include <cstdlib>

PXR_NAMESPACE_OPEN_SCOPE
TF_INSTANTIATE_SINGLETON(ED_NS::ActionRegistry);
PXR_NAMESPACE_CLOSE_SCOPE

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

ActionRegistry::ActionRegistry() {
  TfSingleton<ActionRegistry>::SetInstanceConstructed(*this);
}

ActionRegistry &ActionRegistry::GetInstance() {
  return TfSingleton<ActionRegistry>::GetInstance();
}

ActionBase &ActionRegistry::GetAction(const TfType &type) {
  if (!_actions.contains(type)) {
    auto factory = type.GetFactory<ActionFactoryBase>();
    TF_AXIOM(factory);
    _actions[type] = factory->CreateNewAction();
  }
  return *_actions[type];
}

void ActionRegistry::GetAllActionTypes(std::set<TfType> &types) const {
  TfType::Find<ActionBase>().GetAllDerivedTypes(&types);
}

const std::string &ActionRegistry::GetActionLabel(const TfType &type) const {
  const auto value = PlugRegistry::GetInstance().GetDataFromPluginMetaData(
      type, "displayName");
  return value.IsString() ? value.GetString() : type.GetTypeName();
}

ActionFactoryBase::ActionPtr CreateNewAction(const PXR_NS::TfType &type) {
  auto factory = type.GetFactory<ActionFactoryBase>();
  TF_AXIOM(factory);
  return factory->CreateNewAction();
}

ED_NAMESPACE_CLOSE_SCOPE
