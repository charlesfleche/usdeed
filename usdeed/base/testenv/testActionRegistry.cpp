#include "usdeed/base/action/base.h"
#include "usdeed/base/action/registry.h"
#include "usdeed/base/context/context.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <cstdint>
#include <set>

PXR_NAMESPACE_USING_DIRECTIVE

// Not in a namespace: its TfType name is then the class name.
class TestAction final : public ED_NS::ActionBase {
public:
  void Execute(ED_NS::Context &ctx) override { _executedOn = ctx.GetId(); }

  [[nodiscard]] auto ExecutedOn() const -> uint64_t { return _executedOn; }

private:
  uint64_t _executedOn = 0;
};

REGISTER_ACTION(TestAction)

auto main() -> int {
  const TfType type = TfType::Find<TestAction>();

  std::set<TfType> types;
  ED_NS::ActionRegistry::GetAllActionTypes(types);
  TF_AXIOM(types == std::set<TfType>{type});

  // No plugin declares the type, so the label is the type name.
  const TfErrorMark mark;
  TF_AXIOM(ED_NS::ActionRegistry::GetActionLabel(type) == "TestAction");
  TF_AXIOM(mark.IsClean());

  auto &registry = ED_NS::ActionRegistry::GetInstance();
  auto &action = registry.GetAction(type);
  TF_AXIOM(&registry.GetAction(type) == &action);

  // The registry keeps one action. The factory makes a new one each time, which
  // its owner can destroy.
  const auto *factory = type.GetFactory<ED_NS::ActionFactoryBase>();
  TF_AXIOM(factory);
  const auto other = factory->CreateNewAction();
  TF_AXIOM(other && other.get() != &action);

  ED_NS::Context ctx;
  action.Execute(ctx);
  TF_AXIOM(dynamic_cast<TestAction &>(action).ExecutedOn() == ctx.GetId());
  return 0;
}
