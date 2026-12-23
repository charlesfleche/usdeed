#include "usdeed/base/context/context.h"
#include "usdeed/base/context/manager.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/pxr.h>

#include <memory>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

int main() {
  auto &manager = ED_NS::ContextManager::GetInstance();
  auto &initial = manager.GetCurrentContext();
  TF_AXIOM(&manager.GetCurrentContext() == &initial);
  manager.UpdateCurrentContextIfNeeded();
  TF_AXIOM(&manager.GetCurrentContext() == &initial);

  // The last next context wins.
  manager.SetNextContext(std::make_unique<ED_NS::Context>());
  auto next = std::make_unique<ED_NS::Context>();
  const auto *expected = next.get();
  manager.SetNextContext(std::move(next));
  TF_AXIOM(&manager.GetCurrentContext() == &initial);

  manager.UpdateCurrentContextIfNeeded();
  TF_AXIOM(&manager.GetCurrentContext() == expected);
  manager.UpdateCurrentContextIfNeeded();
  TF_AXIOM(&manager.GetCurrentContext() == expected);
  return 0;
}
