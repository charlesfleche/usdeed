#pragma once

#include "usdeed/base/api.h"
#include "usdeed/base/tool/base.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <concepts>
#include <memory>
#include <set>
#include <string>

ED_NAMESPACE_OPEN_SCOPE

// The tools that the plugins declare. It holds no state: TfType and Plug have
// the list, so there is no object.
class ToolRegistry final {
public:
  ToolRegistry() = delete;

  // A new tool, or null when `type` is not a tool. It loads the plugin of the
  // tool.
  [[nodiscard]] ED_BASE_API static std::unique_ptr<ToolBase>
  CreateTool(const PXR_NS::TfType &type);

  // Neither of these loads a plugin.
  ED_BASE_API static void GetAllToolTypes(std::set<PXR_NS::TfType> &types);
  [[nodiscard]] ED_BASE_API static std::string
  GetToolLabel(const PXR_NS::TfType &type);
};

class ED_BASE_API ToolFactoryBase : public PXR_NS::TfType::FactoryBase {
public:
  [[nodiscard]] virtual std::unique_ptr<ToolBase> CreateNewTool() const = 0;
};

template <std::derived_from<ToolBase> ToolType>
class ToolFactory final : public ToolFactoryBase {
public:
  [[nodiscard]] std::unique_ptr<ToolBase> CreateNewTool() const override {
    return std::make_unique<ToolType>();
  }
};

ED_NAMESPACE_CLOSE_SCOPE

// NOLINTBEGIN(bugprone-macro-parentheses): a type name in parentheses does not
// compile.
#define REGISTER_TOOL(ToolType)                                                \
  PXR_NAMESPACE_OPEN_SCOPE                                                     \
  TF_REGISTRY_FUNCTION(TfType) {                                               \
    TfType::Define<ToolType, TfType::Bases<ED_NS::ToolBase>>()                 \
        .SetFactory<ED_NS::ToolFactory<ToolType>>();                           \
  }                                                                            \
  PXR_NAMESPACE_CLOSE_SCOPE
// NOLINTEND(bugprone-macro-parentheses)
