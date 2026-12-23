#include "usdeed/base/context/context.h"
#include "usdeed/base/context/state.h"
#include "usdeed/base/context/stateregistry.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/pxr.h>

#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

namespace {
// The number of states that were made.
int &Created() {
  static int created = 0;
  return created;
}
} // namespace

class TestState final : public ED_NS::ContextStateBase {
public:
  explicit TestState(ED_NS::Context &ctx) : ED_NS::ContextStateBase(ctx) {
    ++Created();
  }

  ED_NS::Context &Owner() { return _GetContext(); }
};

REGISTER_CONTEXT_STATE(TestState)

int main() {
  ED_NS::Context first;
  ED_NS::Context second;
  TF_AXIOM(first.GetId() != second.GetId());

  // Made on the first access only.
  TF_AXIOM(Created() == 0);
  auto &state = first.Get<TestState>();
  TF_AXIOM(Created() == 1);
  TF_AXIOM(&first.Get<TestState>() == &state);
  TF_AXIOM(&std::as_const(first).Get<TestState>() == &state);
  TF_AXIOM(Created() == 1);
  TF_AXIOM(&state.Owner() == &first);

  // Each context has its own states.
  TF_AXIOM(&second.Get<TestState>() != &state);
  TF_AXIOM(Created() == 2);
  return 0;
}
