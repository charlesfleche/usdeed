#pragma once

#include "usdeed/ed.h"

#include <pxr/base/tf/singleton.h>

#include <memory>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

struct System;

class SystemRegistry {
  SystemRegistry(const SystemRegistry &) = delete;
  SystemRegistry &operator=(const SystemRegistry &) = delete;

public:
  static SystemRegistry &GetInstance();

  int RunSystems();
  void RequestExit();

  void AddSystem(std::unique_ptr<System> &&);

private:
  friend class PXR_NS::TfSingleton<SystemRegistry>;

  SystemRegistry();
  virtual ~SystemRegistry();

  bool _running = false;
  std::vector<std::unique_ptr<System>> systems;
};

ED_NAMESPACE_CLOSE_SCOPE
