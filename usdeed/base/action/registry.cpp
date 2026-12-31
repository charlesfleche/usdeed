#include "usdeed/base/action/registry.h"

#include "usdeed/base/action/base.h"
#include "usdeed/ed.h"
#include <memory>
#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/instantiateSingleton.h>
#include <pxr/base/tf/singleton.h>
#include <pxr/base/tf/token.h>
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

namespace {

// Null when `type` is not an action. IsA() first: GetFactory() loads the plugin
// of the type, and fails for an unknown type.
[[nodiscard]] ActionFactoryBase *FactoryOf(const TfType &type) {
  return type.IsA<ActionBase>() ? type.GetFactory<ActionFactoryBase>()
                                : nullptr;
}

} // namespace

std::unique_ptr<ActionBase> ActionRegistry::CreateAction(const TfType &type) {
  const auto *factory = FactoryOf(type);
  return factory != nullptr ? factory->CreateNewAction() : nullptr;
}

std::unique_ptr<ActionBase>
ActionRegistry::CreateAction(const TfToken &typeName) {
  return CreateAction(TfType::FindByName(typeName.GetString()));
}

bool ActionRegistry::CanExecute(Context &ctx, const TfType &type) {
  const auto *factory = FactoryOf(type);
  return factory != nullptr && factory->CanExecute(ctx);
}

void ActionRegistry::GetAllActionTypes(std::set<TfType> &types) {
  TfType::Find<ActionBase>().GetAllDerivedTypes(&types);
}

std::string ActionRegistry::GetActionLabel(const TfType &type) {
  const auto value = PlugRegistry::GetInstance().GetDataFromPluginMetaData(
      type, "displayName");
  return value.IsString() ? value.GetString() : type.GetTypeName();
}

ED_NAMESPACE_CLOSE_SCOPE
