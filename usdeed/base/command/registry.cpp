#include "usdeed/base/command/registry.h"

#include "usdeed/base/command/base.h"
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
TF_INSTANTIATE_SINGLETON(ED_NS::CommandRegistry);
PXR_NAMESPACE_CLOSE_SCOPE

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

CommandRegistry::CommandRegistry() {
  // False positive: the analyzer does not see that TF_FATAL_ERROR exits.
  // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDeleteLeaks)
  TfSingleton<CommandRegistry>::SetInstanceConstructed(*this);
}

CommandRegistry &CommandRegistry::GetInstance() {
  return TfSingleton<CommandRegistry>::GetInstance();
}

// Public API of the registry object: keep it an instance method.
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
void CommandRegistry::GetAllCommandTypes(std::set<TfType> &types) const {
  TfType::Find<CommandBase>().GetAllDerivedTypes(&types);
}

// Public API of the registry object: keep it an instance method.
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
std::string CommandRegistry::GetCommandLabel(const TfType &type) const {
  const auto value = PlugRegistry::GetInstance().GetDataFromPluginMetaData(
      type, "displayName");
  return value.IsString() ? value.GetString() : type.GetTypeName();
}

CommandFactoryBase::CommandPtr CreateNewCommand(const PXR_NS::TfType &type) {
  auto *factory = type.GetFactory<CommandFactoryBase>();
  TF_AXIOM(factory);
  return factory->CreateNewCommand();
}

ED_NAMESPACE_CLOSE_SCOPE
