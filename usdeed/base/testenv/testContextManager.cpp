#include "usdeed/base/context/context.h"
#include "usdeed/base/context/manager.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/pxr.h>

#include <memory>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

auto main() -> int {
  auto &manager = ED_NS::ContextManager::GetInstance();
  // Compare ids, not addresses: a new context can get the freed address.
  const auto currentId = [&manager] {
    return manager.GetCurrentContext().GetId();
  };

  const auto initialId = currentId();
  TF_AXIOM(currentId() == initialId);
  manager.UpdateCurrentContextIfNeeded();
  TF_AXIOM(currentId() == initialId);

  // The last next context wins.
  manager.SetNextContext(std::make_unique<ED_NS::Context>());
  auto next = std::make_unique<ED_NS::Context>();
  const auto nextId = next->GetId();
  manager.SetNextContext(std::move(next));
  TF_AXIOM(currentId() == initialId);

  manager.UpdateCurrentContextIfNeeded();
  TF_AXIOM(currentId() == nextId);
  manager.UpdateCurrentContextIfNeeded();
  TF_AXIOM(currentId() == nextId);
  return 0;
}
