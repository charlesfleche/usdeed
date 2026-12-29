#include "usdeed/base/action/base.h"
#include "usdeed/base/action/parameter.h"
#include "usdeed/base/action/registry.h"
#include "usdeed/base/context/context.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <cstdint>
#include <set>

PXR_NAMESPACE_USING_DIRECTIVE

// Not in a namespace: its TfType name is then the class name.
class TestAction final : public ED_NS::ActionBase {
public:
  TestAction() { ++Made(); }

  [[nodiscard]] static bool CanExecute(const ED_NS::Context &ctx) {
    return ctx.GetId() != 0;
  }

  // The number of objects made.
  static int &Made() {
    static int made = 0;
    return made;
  }

  ED_NS::ActionResult Execute(ED_NS::Context &ctx) override {
    _executedOn = ctx.GetId();
    return ED_NS::ActionResult::Success();
  }

  [[nodiscard]] uint64_t ExecutedOn() const { return _executedOn; }

private:
  uint64_t _executedOn = 0;
};

REGISTER_ACTION(TestAction)

namespace {

// Without CanExecute(), or with a wrong one, an action cannot be registered.
struct NoCanExecute : ED_NS::ActionBase {};
struct MemberCanExecute : ED_NS::ActionBase {
  bool CanExecute(ED_NS::Context &ctx);
};
struct WrongResult : ED_NS::ActionBase {
  static int CanExecute(ED_NS::Context &ctx);
};
static_assert(ED_NS::Action<TestAction>);
static_assert(!ED_NS::Action<NoCanExecute>);
static_assert(!ED_NS::Action<MemberCanExecute>);
static_assert(!ED_NS::Action<WrongResult>);

} // namespace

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
  const TfToken name("name");
  TF_AXIOM(action->FindParameter(name) == nullptr);

  ED_NS::Context ctx;
  // Without an object of the action.
  const int made = TestAction::Made();
  TF_AXIOM(ED_NS::ActionRegistry::CanExecute(ctx, type));
  // cppcheck does not see that the registry could make an object.
  // cppcheck-suppress knownConditionTrueFalse
  TF_AXIOM(TestAction::Made() == made);

  // Not actions: null, without an error.
  for (const TfType &wrong :
       {TfType(), TfType::Find<int>(), TfType::Find<ED_NS::ActionBase>()}) {
    TF_AXIOM(!ED_NS::ActionRegistry::CreateAction(wrong));
    TF_AXIOM(!ED_NS::ActionRegistry::CanExecute(ctx, wrong));
  }
  TF_AXIOM(mark.IsClean());

  TF_AXIOM(!action->NeedsValue(
      ctx, ED_NS::Parameter({.name = name,
                             .value = VtValue(1),
                             .requirement = ED_NS::Requirement::Required})));
  TF_AXIOM(action->NeedsValue(
      ctx, ED_NS::Parameter({.name = name,
                             .type = TfType::Find<int>(),
                             .requirement = ED_NS::Requirement::Required})));
  TF_AXIOM(action->GetQuestion(ctx).empty() && action->CanUpdate());
  TF_AXIOM(action->Execute(ctx) == ED_NS::ActionStatus::Success);
  TF_AXIOM(!action->Update(ctx));
  TF_AXIOM(dynamic_cast<TestAction &>(*action).ExecutedOn() == ctx.GetId());
  return 0;
}
