#include "usdeed/core/context/action.h"

#include "usdeed/core/context/stage.h"
#include "usdeed/core/undo/diff.h"
#include "usdeed/core/undo/tracker.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/command/base.h>
#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/context/state.h>
#include <usdeed/base/context/stateregistry.h>

#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <memory>
#include <string>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

// The entry of a run in the undo stack. It becomes obsolete when a layer is not
// as the run, or its undo, left it.
class DiffCommand final : public CommandBase {
public:
  DiffCommand(LayersDiff diff, std::string text) : _diff(std::move(diff)) {
    SetText(std::move(text));
  }

  void Redo() override {
    if (!_diff.Redo()) {
      TF_WARN("Cannot redo %s: the layers changed", GetText().c_str());
      SetObsolete();
    }
  }

  void Undo() override {
    if (!_diff.Undo()) {
      TF_WARN("Cannot undo %s: the layers changed", GetText().c_str());
      SetObsolete();
    }
  }

private:
  LayersDiff _diff;
};

} // namespace

ActionState::ActionState(Context &ctx) : ContextStateBase(ctx) {}

ActionState::~ActionState() = default;

const CommandStack &ActionState::GetCommandStack() const { return _commands; }

ActionResult ActionState::Run(const TfType &type) {
  Context &ctx = GetContext();
  const auto action = ActionRegistry::CreateAction(type);
  if (!_tracker) {
    _tracker = std::make_unique<LayerTracker>(GetValidStage(ctx));
  }

  if (_tracker->IsRecording()) {
    return action->Execute(ctx);
  }

  _tracker->Start();
  const ActionResult result = action->Execute(ctx);
  auto [diff, missed] = _tracker->Stop();
  std::string label = ActionRegistry::GetActionLabel(type);

  if (result != ActionResult::Success) {
    if (!diff.Undo() || missed) {
      TF_WARN("Some changes of %s cannot be rolled back: they stay",
              label.c_str());
    }
    if (result == ActionResult::Failed) {
      TF_RUNTIME_ERROR("%s failed", label.c_str());
    }
  } else if (missed) {
    TF_WARN("%s cannot be undone: an edit was not recorded", label.c_str());
  } else if (!diff.IsEmpty()) {
    _commands.PushCommand(
        std::make_shared<DiffCommand>(std::move(diff), std::move(label)));
  }
  return result;
}

ActionResult ActionState::Undo() { return Step(Direction::Undo); }

ActionResult ActionState::Redo() { return Step(Direction::Redo); }

ActionResult ActionState::Step(Direction direction) {
  const bool inRun = _tracker && _tracker->IsRecording();
  if (inRun) {
    // The run would hold edits from before and from after the step, and its
    // entry would then be wrong.
    if (!_tracker->IsUntouched()) {
      TF_RUNTIME_ERROR("An action cannot undo or redo after its edits");
      return ActionResult::Failed;
    }
    // The record is empty: drop it, and start a new one after the step. So what
    // the step edits is not a part of the run.
    static_cast<void>(_tracker->Stop());
  }
  if (direction == Direction::Undo) {
    _commands.Undo();
  } else {
    _commands.Redo();
  }
  if (inRun) {
    _tracker->Start();
  }
  return ActionResult::Success;
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::ActionState)
