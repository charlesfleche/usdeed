#include "usdeed/base/action/base.h"
#include "usdeed/base/action/parameter.h"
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
  ED_NS::ActionResult Execute(ED_NS::Context &ctx,
                              const ED_NS::Parameters & /*params*/) override {
    _executedOn = ctx.GetId();
    return ED_NS::ActionResult::Success();
  }

  [[nodiscard]] uint64_t ExecutedOn() const { return _executedOn; }

private:
  uint64_t _executedOn = 0;
};

REGISTER_ACTION(TestAction)

int main() {
  const TfType type = TfType::Find<TestAction>();

  std::set<TfType> types;
  ED_NS::ActionRegistry::GetAllActionTypes(types);
  TF_AXIOM(types == std::set<TfType>{type});

  // No plugin declares the type, so the label is the type name.
  const TfErrorMark mark;
  TF_AXIOM(ED_NS::ActionRegistry::GetActionLabel(type) == "TestAction");
  TF_AXIOM(mark.IsClean());

  // Each run gets its own action.
  const auto action = ED_NS::ActionRegistry::CreateAction(type);
  const auto other = ED_NS::ActionRegistry::CreateAction(type);
  TF_AXIOM(action && other && action != other);
  TF_AXIOM(&ED_NS::ActionRegistry::GetInstance() ==
           &ED_NS::ActionRegistry::GetInstance());

  // No parameter by default.
  TF_AXIOM(action->GetParameters().empty());

  ED_NS::Context ctx;
  ED_NS::Parameters params;
  action->Prepare(ctx, params);
  TF_AXIOM(action->Execute(ctx, params) == ED_NS::ActionStatus::Success);
  TF_AXIOM(!action->Update(ctx, params));
  TF_AXIOM(dynamic_cast<TestAction &>(*action).ExecutedOn() == ctx.GetId());
  return 0;
}
