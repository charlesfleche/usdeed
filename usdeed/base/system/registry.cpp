#include "usdeed/base/system/registry.h"
#include "usdeed/base/context/manager.h"
#include "usdeed/base/system/system.h"

#include "usdeed/ed.h"
#include <memory>
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/instantiateSingleton.h>
#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/singleton.h>
#include <pxr/pxr.h>
#include <utility>

PXR_NAMESPACE_OPEN_SCOPE
TF_INSTANTIATE_SINGLETON(ED_NS::SystemRegistry);
PXR_NAMESPACE_CLOSE_SCOPE

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

SystemRegistry::SystemRegistry() {
  TfSingleton<SystemRegistry>::SetInstanceConstructed(*this);

  TfRegistryManager::GetInstance().SubscribeTo<SystemRegistry>();
}

SystemRegistry::~SystemRegistry() {
  TfRegistryManager::GetInstance().UnsubscribeFrom<SystemRegistry>();
}

auto SystemRegistry::GetInstance() -> SystemRegistry & {
  return TfSingleton<SystemRegistry>::GetInstance();
}

auto SystemRegistry::RunSystems() -> int {
  auto &manager = ContextManager::GetInstance();

  // Only a system can stop the loop.
  if (systems.empty()) {
    TF_RUNTIME_ERROR("No system is registered");
    return 1;
  }

  _running = true;
  // A system calls RequestExit() from Run().
  // cppcheck-suppress knownConditionTrueFalse
  while (_running) {
    Context &ctx = manager.GetCurrentContext();
    for (auto &system : systems) {
      TF_VERIFY(system);
      system->Run(ctx);
    }
    manager.UpdateCurrentContextIfNeeded();
  }
  // This registry is never destroyed: destroy the systems here, so that their
  // destructors run.
  systems.clear();
  return 0;
}

void SystemRegistry::RequestExit() { _running = false; }

void SystemRegistry::AddSystem(std::unique_ptr<System> &&system) {
  systems.push_back(std::move(system));
}

ED_NAMESPACE_CLOSE_SCOPE
