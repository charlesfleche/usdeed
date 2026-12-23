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

// The context of each Run.
[[nodiscard]] std::vector<uint64_t> &FirstRuns() {
  static std::vector<uint64_t> runs;
  return runs;
}

[[nodiscard]] std::vector<uint64_t> &SecondRuns() {
  static std::vector<uint64_t> runs;
  return runs;
}

// Expires when First is destroyed.
[[nodiscard]] std::weak_ptr<int> &FirstAlive() {
  static std::weak_ptr<int> alive;
  return alive;
}

// Asks for a new context in the first iteration, and exits in the second one.
class First final : public ED_NS::System {
public:
  First() { FirstAlive() = _alive; }

  void Run(ED_NS::Context &ctx) override {
    FirstRuns().push_back(ctx.GetId());
    if (FirstRuns().size() == 1) {
      ED_NS::ContextManager::GetInstance().SetNextContext(
          std::make_unique<ED_NS::Context>());
    } else {
      ED_NS::SystemRegistry::GetInstance().SetExitCode(3);
      ED_NS::SystemRegistry::GetInstance().RequestExit();
    }
  }

private:
  std::shared_ptr<int> _alive = std::make_shared<int>();
};

// Added after First: it still runs in the iteration that asks for the exit.
class Second final : public ED_NS::System {
public:
  void Run(ED_NS::Context &ctx) override {
    SecondRuns().push_back(ctx.GetId());
  }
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
  TF_AXIOM(ED_NS::SystemRegistry::GetInstance().RunSystems() == 3);

  TF_AXIOM(FirstRuns().size() == 2);
  TF_AXIOM(SecondRuns() == FirstRuns());
  // The new context is used from the next iteration only.
  TF_AXIOM(FirstRuns()[0] != FirstRuns()[1]);
  // RunSystems destroys the systems before it returns.
  TF_AXIOM(FirstAlive().expired());
  return 0;
}
