#include <usdeed/base/system/registry.h>

#include <pxr/base/plug/plugin.h>
#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/diagnosticLite.h>

#include "usdeed/ed.h"
#include <iostream>
#include <pxr/pxr.h>

PXR_NAMESPACE_USING_DIRECTIVE

auto main() -> int {
  const auto &&registered =
      PlugRegistry::GetInstance().RegisterPlugins(ED_CORE_PLUGINFO);
  TF_AXIOM(!registered.empty());

  for (const auto &plugin : registered) {
    std::cout << plugin->GetName() << " " << plugin->IsLoaded() << " "
              << plugin->GetPath() << " " << plugin->GetResourcePath() << '\n';

    // The cli should load some systems by default,
    // but also be configurable from arguments
    plugin->Load();
  }

  return ED_NS::SystemRegistry::GetInstance().RunSystems();
}
