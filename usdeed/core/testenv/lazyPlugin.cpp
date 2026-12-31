// A plugin that testRun loads: an action that cannot run. The test cannot know
// it before the code of the plugin is there.

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/pxr.h>

PXR_NAMESPACE_USING_DIRECTIVE

// Not in a namespace: its TfType name is then the class name.
class LazyAction final : public ED_NS::ActionBase {
public:
  [[nodiscard]] static bool CanExecute(ED_NS::Context & /*ctx*/) {
    return false;
  }
  ED_NS::ActionResult Execute(ED_NS::Context & /*ctx*/) override {
    return {.status = ED_NS::ActionStatus::Done};
  }
};

REGISTER_ACTION(LazyAction)
