#pragma once

#include "usdeed/base/command/base.h"

#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/singleton.h>
#include <pxr/base/tf/type.h>

#include <concepts>
#include <memory>
#include <set>
#include <string>

ED_NAMESPACE_OPEN_SCOPE

class CommandRegistry {
  CommandRegistry(const CommandRegistry &) = delete;
  CommandRegistry &operator=(const CommandRegistry &) = delete;

public:
  static CommandRegistry &GetInstance();

  void GetAllCommandTypes(std::set<PXR_NS::TfType> &) const;
  std::string GetCommandLabel(const PXR_NS::TfType &) const;

private:
  friend class PXR_NS::TfSingleton<CommandRegistry>;

  CommandRegistry();
  virtual ~CommandRegistry() = default;
};

class CommandFactoryBase : public PXR_NS::TfType::FactoryBase {
public:
  typedef std::unique_ptr<CommandBase> CommandPtr;

  virtual CommandPtr CreateNewCommand() const = 0;
};

template <std::derived_from<CommandBase> T>
class CommandFactory : public CommandFactoryBase {
public:
  typedef std::unique_ptr<T> TypedCommandPtr;

  CommandPtr CreateNewCommand() const override {
    return CreateNewTypedCommand();
  }
  TypedCommandPtr CreateNewTypedCommand() const {
    return std::make_unique<T>();
  }
};

CommandFactoryBase::CommandPtr CreateNewCommand(const PXR_NS::TfType &);

template <std::derived_from<CommandBase> CommandType>
CommandFactory<CommandType>::TypedCommandPtr CreateNewCommand() {
  const auto &type = PXR_NS::TfType::Find<CommandType>();
  auto factory = type.template GetFactory<CommandFactory<CommandType>>();
  // TF_AXIOM uses unqualified pxr names.
  PXR_NAMESPACE_USING_DIRECTIVE
  TF_AXIOM(factory);
  return factory->CreateNewTypedCommand();
}

ED_NAMESPACE_CLOSE_SCOPE

#define REGISTER_COMMAND(CommandType)                                          \
  PXR_NAMESPACE_OPEN_SCOPE                                                     \
                                                                               \
  TF_REGISTRY_FUNCTION(TfType) {                                               \
    TfType::Define<CommandType, TfType::Bases<ED_NS::CommandBase>>()           \
        .SetFactory<ED_NS::CommandFactory<CommandType>>();                     \
  }                                                                            \
  PXR_NAMESPACE_CLOSE_SCOPE
