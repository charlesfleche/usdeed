#include "usdeed/base/command/registry.h"

#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/instantiateSingleton.h>
#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/singleton.h>

#include <cstdlib>

PXR_NAMESPACE_OPEN_SCOPE
TF_INSTANTIATE_SINGLETON(ED_NS::CommandRegistry);
PXR_NAMESPACE_CLOSE_SCOPE

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

CommandRegistry::CommandRegistry() {
  TfSingleton<CommandRegistry>::SetInstanceConstructed(*this);
}

CommandRegistry &CommandRegistry::GetInstance() {
  return TfSingleton<CommandRegistry>::GetInstance();
}

void CommandRegistry::GetAllCommandTypes(std::set<TfType> &types) const {
  TfType::Find<CommandBase>().GetAllDerivedTypes(&types);
}

std::string CommandRegistry::GetCommandLabel(const TfType &type) const {
  const auto value = PlugRegistry::GetInstance().GetDataFromPluginMetaData(
      type, "displayName");
  return value.IsString() ? value.GetString() : type.GetTypeName();
}

CommandFactoryBase::CommandPtr CreateNewCommand(const PXR_NS::TfType &type) {
  auto factory = type.GetFactory<CommandFactoryBase>();
  TF_AXIOM(factory);
  return factory->CreateNewCommand();
}

ED_NAMESPACE_CLOSE_SCOPE
