#include "usdeed/core/context/stage.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/context/manager.h>

#include <pxr/pxr.h>

#include <memory>
#include <string>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

// Starts again with an empty stage in memory. A context keeps its stage, so the
// new stage needs a new context: the undo history and the selection are lost
// with the old one.
class NewStageAction final : public ActionBase {
public:
  [[nodiscard]] std::string GetQuestion(Context &ctx) const override {
    return StageState::GetUnsavedLayers(GetValidStage(ctx)).empty()
               ? ""
               : "The stage has unsaved changes. A new stage loses them.";
  }

  // The same context as the one of the start of the app. The main loop takes it
  // between two iterations, and then destroys the old one.
  ActionResult Execute(Context & /*ctx*/,
                       const Parameters & /*params*/) override {
    ContextManager::GetInstance().SetNextContext(std::make_unique<Context>());
    return ActionResult::Success;
  }
};

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::NewStageAction)
