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

SystemRegistry &SystemRegistry::GetInstance() {
  return TfSingleton<SystemRegistry>::GetInstance();
}

int SystemRegistry::RunSystems() {
  auto &manager = ContextManager::GetInstance();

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
  return _exitCode;
}

void SystemRegistry::RequestExit() { _running = false; }

void SystemRegistry::SetExitCode(int code) { _exitCode = code; }

void SystemRegistry::AddSystem(std::unique_ptr<System> &&system) {
  systems.push_back(std::move(system));
}

ED_NAMESPACE_CLOSE_SCOPE
