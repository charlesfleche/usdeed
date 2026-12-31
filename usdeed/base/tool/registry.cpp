#include "usdeed/base/tool/registry.h"

#include "usdeed/base/tool/base.h"
#include "usdeed/ed.h"
#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <memory>
#include <set>
#include <string>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

std::unique_ptr<ToolBase> ToolRegistry::CreateTool(const TfType &type) {
  // IsA() first: GetFactory() loads the plugin of the type, and fails for an
  // unknown type.
  const auto *factory =
      type.IsA<ToolBase>() ? type.GetFactory<ToolFactoryBase>() : nullptr;
  return factory != nullptr ? factory->CreateNewTool() : nullptr;
}

void ToolRegistry::GetAllToolTypes(std::set<TfType> &types) {
  TfType::Find<ToolBase>().GetAllDerivedTypes(&types);
}

std::string ToolRegistry::GetToolLabel(const TfType &type) {
  const auto value = PlugRegistry::GetInstance().GetDataFromPluginMetaData(
      type, "displayName");
  return value.IsString() ? value.GetString() : type.GetTypeName();
}

ED_NAMESPACE_CLOSE_SCOPE
