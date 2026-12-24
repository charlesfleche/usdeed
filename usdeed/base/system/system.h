#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <concepts>
#include <memory>

ED_NAMESPACE_OPEN_SCOPE

class Context;

class ED_BASE_API System {
public:
  System() = default;
  virtual ~System() = default;

  virtual void Run(Context &) = 0;

private:
  ED_DISABLE_COPY_AND_ASSIGN(System);
};

class ED_BASE_API SystemFactoryBase : public PXR_NS::TfType::FactoryBase {
public:
  [[nodiscard]] virtual auto New() const -> std::unique_ptr<System> = 0;
};

template <std::derived_from<System> T>
class SystemFactory final : public SystemFactoryBase {
public:
  [[nodiscard]] auto New() const -> std::unique_ptr<System> override {
    return std::make_unique<T>();
  }
};

ED_NAMESPACE_CLOSE_SCOPE
