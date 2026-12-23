#pragma once

#include "usdeed/ed.h"

#include <pxr/base/tf/singleton.h>

#include <memory>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

class System;

class SystemRegistry {
public:
  static SystemRegistry &GetInstance();

  int RunSystems();
  void RequestExit();

  void AddSystem(std::unique_ptr<System> &&system);

private:
  friend class PXR_NS::TfSingleton<SystemRegistry>;

  ED_DISABLE_COPY_AND_ASSIGN(SystemRegistry);

  SystemRegistry();
  ~SystemRegistry();

  bool _running = false;
  std::vector<std::unique_ptr<System>> systems;
};

ED_NAMESPACE_CLOSE_SCOPE
