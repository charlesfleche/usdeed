#include "usdeed/base/action/registry.h"

#include "usdeed/base/action/base.h"
#include "usdeed/ed.h"
#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/instantiateSingleton.h>
#include <pxr/base/tf/singleton.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>
#include <set>
#include <string>

PXR_NAMESPACE_OPEN_SCOPE
TF_INSTANTIATE_SINGLETON(ED_NS::ActionRegistry);
PXR_NAMESPACE_CLOSE_SCOPE

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

ActionRegistry::ActionRegistry() {
  // False positive: the analyzer does not see that TF_FATAL_ERROR exits.
  // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDeleteLeaks)
  TfSingleton<ActionRegistry>::SetInstanceConstructed(*this);
}

ActionRegistry &ActionRegistry::GetInstance() {
  return TfSingleton<ActionRegistry>::GetInstance();
}

ActionBase &ActionRegistry::GetAction(const TfType &type) {
  if (!_actions.contains(type)) {
    auto *factory = type.GetFactory<ActionFactoryBase>();
    TF_AXIOM(factory);
    _actions[type] = factory->CreateNewAction();
  }
  return *_actions[type];
}

// Public API of the registry object: keep it an instance method.
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
void ActionRegistry::GetAllActionTypes(std::set<TfType> &types) const {
  TfType::Find<ActionBase>().GetAllDerivedTypes(&types);
}

// Public API of the registry object: keep it an instance method.
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
std::string ActionRegistry::GetActionLabel(const TfType &type) const {
  const auto value = PlugRegistry::GetInstance().GetDataFromPluginMetaData(
      type, "displayName");
  return value.IsString() ? value.GetString() : type.GetTypeName();
}

ED_NAMESPACE_CLOSE_SCOPE
