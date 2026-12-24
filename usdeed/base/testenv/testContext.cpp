#include "usdeed/base/context/context.h"
#include "usdeed/base/context/state.h"
#include "usdeed/base/context/stateregistry.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/pxr.h>

#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

class TestState final : public ED_NS::ContextStateBase {
public:
  explicit TestState(ED_NS::Context &ctx) : ED_NS::ContextStateBase(ctx) {
    ++created;
  }

  [[nodiscard]] auto Owner() -> ED_NS::Context & { return GetContext(); }

  // The number of states that were made.
  static inline int created = 0;
};

REGISTER_CONTEXT_STATE(TestState)

auto main() -> int {
  ED_NS::Context first;
  ED_NS::Context second;
  TF_AXIOM(first.GetId() != second.GetId());

  // False positive: cppcheck does not see that Get calls the constructor,
  // through the factory.
  // cppcheck-suppress-begin knownConditionTrueFalse
  // Made on the first access only.
  TF_AXIOM(TestState::created == 0);
  auto &state = first.Get<TestState>();
  TF_AXIOM(TestState::created == 1);
  TF_AXIOM(&first.Get<TestState>() == &state);
  TF_AXIOM(&std::as_const(first).Get<TestState>() == &state);
  TF_AXIOM(TestState::created == 1);
  TF_AXIOM(&state.Owner() == &first);

  // Each context has its own states.
  TF_AXIOM(&second.Get<TestState>() != &state);
  TF_AXIOM(TestState::created == 2);
  // cppcheck-suppress-end knownConditionTrueFalse
  return 0;
}
