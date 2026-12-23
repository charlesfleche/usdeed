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
  [[nodiscard]] ED_BASE_API static SystemRegistry &GetInstance();

  // Call it once: it destroys the systems before it returns.
  [[nodiscard]] ED_BASE_API int RunSystems();
  ED_BASE_API void RequestExit();
  // The value that RunSystems returns. 0 by default.
  void SetExitCode(int code) { _exitCode = code; }

  ED_BASE_API void AddSystem(std::unique_ptr<System> &&system);

private:
  friend class PXR_NS::TfSingleton<SystemRegistry>;

  ED_DISABLE_COPY_AND_ASSIGN(SystemRegistry);

  SystemRegistry();
  ~SystemRegistry();

  bool _running = false;
  int _exitCode = 0;
  std::vector<std::unique_ptr<System>> systems;
};

ED_NAMESPACE_CLOSE_SCOPE
