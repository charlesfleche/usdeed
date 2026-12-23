#include "usdeed/base/context/context.h"
#include "usdeed/base/context/manager.h"
#include "usdeed/base/system/registry.h"
#include "usdeed/base/system/system.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/registryManager.h>
#include <pxr/pxr.h>

#include <cstdint>
#include <memory>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

namespace {

std::vector<uint64_t> firstRuns;
std::vector<uint64_t> secondRuns;

// Asks for a new context in the first iteration, and exits in the second one.
class First final : public ED_NS::System {
public:
  void Run(ED_NS::Context &ctx) override {
    firstRuns.push_back(ctx.GetId());
    if (firstRuns.size() == 1) {
      ED_NS::ContextManager::GetInstance().SetNextContext(
          std::make_unique<ED_NS::Context>());
    } else {
      ED_NS::SystemRegistry::GetInstance().RequestExit();
    }
  }
};

// Added after First: it still runs in the iteration that asks for the exit.
class Second final : public ED_NS::System {
public:
  void Run(ED_NS::Context &ctx) override { secondRuns.push_back(ctx.GetId()); }
};

} // namespace

PXR_NAMESPACE_OPEN_SCOPE
TF_REGISTRY_FUNCTION(ED_NS::SystemRegistry) {
  auto &registry = ED_NS::SystemRegistry::GetInstance();
  registry.AddSystem(std::make_unique<First>());
  registry.AddSystem(std::make_unique<Second>());
}
PXR_NAMESPACE_CLOSE_SCOPE

int main() {
  TF_AXIOM(ED_NS::SystemRegistry::GetInstance().RunSystems() == 0);

  TF_AXIOM(firstRuns.size() == 2);
  TF_AXIOM(secondRuns == firstRuns);
  // The new context is used from the next iteration only.
  TF_AXIOM(firstRuns[0] != firstRuns[1]);
  return 0;
}
