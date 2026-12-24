#include <usdeed/base/context/context.h>
#include <usdeed/base/system/registry.h>

#include <pxr/base/plug/plugin.h>
#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/diagnostic.h>

#include <iostream>

PXR_NAMESPACE_USING_DIRECTIVE

int main(void) {
  const auto &&registered = PlugRegistry::GetInstance().RegisterPlugins(
      ED_CORE_PLUGINFO);
  TF_AXIOM(registered.size() > 0);

  for (const auto &plugin : registered) {
    std::cout << plugin->GetName() << " " << plugin->IsLoaded() << " "
              << plugin->GetPath() << " " << plugin->GetResourcePath()
              << std::endl;

    // The cli should load some systems by default,
    // but also be configurable from arguments
    plugin->Load();
  }

  return ED_NS::SystemRegistry::GetInstance().RunSystems();
}
