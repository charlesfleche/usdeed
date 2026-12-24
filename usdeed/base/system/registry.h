#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/singleton.h>
#include <pxr/pxr.h>

#include <memory>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

class System;

class SystemRegistry final {
public:
  [[nodiscard]] ED_BASE_API static auto GetInstance() -> SystemRegistry &;

  // Call it once: it destroys the systems before it returns.
  // Returns 1, with an error, if no system is registered.
  [[nodiscard]] ED_BASE_API auto RunSystems() -> int;
  ED_BASE_API void RequestExit();

  ED_BASE_API void AddSystem(std::unique_ptr<System> &&system);

private:
  friend class PXR_NS::TfSingleton<SystemRegistry>;

  ED_DISABLE_COPY_AND_ASSIGN(SystemRegistry);

  SystemRegistry();
  ~SystemRegistry();

  bool _running = false;
  std::vector<std::unique_ptr<System>> systems;
};

ED_NAMESPACE_CLOSE_SCOPE
