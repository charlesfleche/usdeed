#pragma once

#include "usdeed/ed.h"

#include <pxr/base/tf/type.h>

#include <concepts>
#include <memory>

ED_NAMESPACE_OPEN_SCOPE

class Context;

class System {
public:
  virtual ~System() = default;

  virtual void Run(Context &) = 0;
};

class SystemFactoryBase : public PXR_NS::TfType::FactoryBase {
public:
  [[nodiscard]] virtual std::unique_ptr<System> New() const = 0;
};

template <std::derived_from<System> T>
class SystemFactory : public SystemFactoryBase {
public:
  [[nodiscard]] std::unique_ptr<System> New() const override {
    return std::make_unique<T>();
  }
};

ED_NAMESPACE_CLOSE_SCOPE
