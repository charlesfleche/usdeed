#pragma once

#include "usdeed/base/api.h"
#include "usdeed/base/command/base.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/singleton.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <concepts>
#include <memory>
#include <set>
#include <string>

ED_NAMESPACE_OPEN_SCOPE

class CommandRegistry final {
public:
  [[nodiscard]] ED_BASE_API static auto GetInstance() -> CommandRegistry &;

  ED_BASE_API static void GetAllCommandTypes(std::set<PXR_NS::TfType> &types);
  [[nodiscard]] ED_BASE_API static auto
  GetCommandLabel(const PXR_NS::TfType &type) -> std::string;

private:
  friend class PXR_NS::TfSingleton<CommandRegistry>;

  ED_DISABLE_COPY_AND_ASSIGN(CommandRegistry);

  CommandRegistry();
  ~CommandRegistry() = default;
};

class ED_BASE_API CommandFactoryBase : public PXR_NS::TfType::FactoryBase {
public:
  using CommandPtr = std::unique_ptr<CommandBase>;

  [[nodiscard]] virtual auto CreateNewCommand() const -> CommandPtr = 0;
};

template <std::derived_from<CommandBase> T>
class CommandFactory final : public CommandFactoryBase {
public:
  using TypedCommandPtr = std::unique_ptr<T>;

  [[nodiscard]] auto CreateNewCommand() const -> CommandPtr override {
    return CreateNewTypedCommand();
  }
  [[nodiscard]] auto CreateNewTypedCommand() const -> TypedCommandPtr {
    return std::make_unique<T>();
  }
};

[[nodiscard]] ED_BASE_API auto CreateNewCommand(const PXR_NS::TfType &type)
    -> CommandFactoryBase::CommandPtr;

template <std::derived_from<CommandBase> CommandType>
[[nodiscard]] auto CreateNewCommand()
    -> CommandFactory<CommandType>::TypedCommandPtr {
  const auto &type = PXR_NS::TfType::Find<CommandType>();
  auto factory = type.template GetFactory<CommandFactory<CommandType>>();
  // TF_AXIOM uses unqualified pxr names.
  PXR_NAMESPACE_USING_DIRECTIVE
  TF_AXIOM(factory);
  return factory->CreateNewTypedCommand();
}

ED_NAMESPACE_CLOSE_SCOPE

// NOLINTBEGIN(bugprone-macro-parentheses): a type name in parentheses does not
// compile.
#define REGISTER_COMMAND(CommandType)                                          \
  PXR_NAMESPACE_OPEN_SCOPE                                                     \
                                                                               \
  TF_REGISTRY_FUNCTION(TfType) {                                               \
    TfType::Define<CommandType, TfType::Bases<ED_NS::CommandBase>>()           \
        .SetFactory<ED_NS::CommandFactory<CommandType>>();                     \
  }                                                                            \
  PXR_NAMESPACE_CLOSE_SCOPE
// NOLINTEND(bugprone-macro-parentheses)
