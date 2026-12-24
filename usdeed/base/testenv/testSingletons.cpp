// The app never destroys the singletons: TfSingleton does it only when
// DeleteInstance is called. This test calls it, to run their destructors.

#include "usdeed/base/action/base.h"
#include "usdeed/base/action/registry.h"
#include "usdeed/base/context/context.h"
#include "usdeed/base/context/manager.h"
#include "usdeed/base/panel/base.h"
#include "usdeed/base/panel/registry.h"
#include "usdeed/base/panel/type.h"
#include "usdeed/base/system/registry.h"
#include "usdeed/base/system/system.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/singleton.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <memory>

PXR_NAMESPACE_USING_DIRECTIVE

namespace {

// Expires when the last T is destroyed.
template <typename T> [[nodiscard]] auto Alive() -> std::weak_ptr<int> & {
  static std::weak_ptr<int> alive;
  return alive;
}

} // namespace

class TestAction final : public ED_NS::ActionBase {
public:
  TestAction() { Alive<TestAction>() = _alive; }

  void Execute(ED_NS::Context & /*ctx*/) override {}

private:
  std::shared_ptr<int> _alive = std::make_shared<int>();
};
REGISTER_ACTION(TestAction)

class TestPanel final : public ED_NS::PanelBase {
public:
  TestPanel() { Alive<TestPanel>() = _alive; }

  void Draw(ED_NS::Context & /*ctx*/) override {}

private:
  std::shared_ptr<int> _alive = std::make_shared<int>();
};
REGISTER_PANEL(TestPanel)

namespace {

class TestSystem final : public ED_NS::System {
public:
  TestSystem() { Alive<TestSystem>() = _alive; }

  void Run(ED_NS::Context & /*ctx*/) override {}

private:
  std::shared_ptr<int> _alive = std::make_shared<int>();
};

// The singleton owns one T. Its destructor destroys it.
template <typename Singleton, typename T> void TestDelete() {
  TF_AXIOM(TfSingleton<Singleton>::CurrentlyExists());
  TF_AXIOM(!Alive<T>().expired());
  TfSingleton<Singleton>::DeleteInstance();
  TF_AXIOM(!TfSingleton<Singleton>::CurrentlyExists());
  TF_AXIOM(Alive<T>().expired());
}

} // namespace

auto main() -> int {
  (void)ED_NS::ActionRegistry::GetInstance().GetAction(
      TfType::Find<TestAction>());
  TestDelete<ED_NS::ActionRegistry, TestAction>();

  (void)ED_NS::PanelRegistry::GetInstance();
  TestDelete<ED_NS::PanelRegistry, TestPanel>();

  ED_NS::SystemRegistry::GetInstance().AddSystem(
      std::make_unique<TestSystem>());
  TestDelete<ED_NS::SystemRegistry, TestSystem>();

  // The next manager starts with a new context.
  const auto oldId =
      ED_NS::ContextManager::GetInstance().GetCurrentContext().GetId();
  TfSingleton<ED_NS::ContextManager>::DeleteInstance();
  TF_AXIOM(!TfSingleton<ED_NS::ContextManager>::CurrentlyExists());
  TF_AXIOM(ED_NS::ContextManager::GetInstance().GetCurrentContext().GetId() !=
           oldId);
  return 0;
}
