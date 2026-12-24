#include "usdeed/base/panel/registry.h"
#include "usdeed/base/panel/base.h"
#include "usdeed/base/panel/type.h"

#include "usdeed/ed.h"
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/instantiateSingleton.h>
#include <pxr/base/tf/singleton.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>
#include <set>

PXR_NAMESPACE_OPEN_SCOPE
TF_INSTANTIATE_SINGLETON(ED_NS::PanelRegistry);
PXR_NAMESPACE_CLOSE_SCOPE

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

PanelRegistry::PanelRegistry() {
  TfSingleton<PanelRegistry>::SetInstanceConstructed(*this);

  // TODO: panels lazy loading
  // TfRegistryManager::GetInstance().SubscribeTo<PanelRegistry>();

  auto &&type = TfType::Find<PanelBase>();
  std::set<TfType> types;
  type.GetAllDerivedTypes(&types);
  for (auto &&derived : types) {
    auto *factory = derived.GetFactory<PanelFactoryBase>();
    if (factory != nullptr) {
      _panels.push_back(factory->CreateNewPanel());
    }
  }
}

auto PanelRegistry::GetInstance() -> PanelRegistry & {
  return TfSingleton<PanelRegistry>::GetInstance();
}

void PanelRegistry::Draw(Context &ctx) {
  for (auto &panel : _panels) {
    TF_AXIOM(panel);

    panel->Draw(ctx);
  }
}

ED_NAMESPACE_CLOSE_SCOPE
