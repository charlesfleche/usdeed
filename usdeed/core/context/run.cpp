#include "usdeed/core/context/run.h"

#include "usdeed/core/context/command.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/core/undo/diff.h"
#include "usdeed/core/undo/tracker.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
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

DiffCommand::DiffCommand(LayersDiff diff, std::string text)
    : _diff(std::move(diff)) {
  SetText(std::move(text));
}

void DiffCommand::Redo() {
  if (!_diff.Redo()) {
    TF_WARN("Cannot redo %s: the layers changed", GetText().c_str());
    SetObsolete();
  }
}

void DiffCommand::Undo() {
  if (!_diff.Undo()) {
    TF_WARN("Cannot undo %s: the layers changed", GetText().c_str());
    SetObsolete();
  }
}

RunState::RunState(Context &ctx) : ContextStateBase(ctx) {}

RunState::~RunState() = default;

const ActionBase *RunState::GetAction() const { return _action.get(); }

const DiffCommand *RunState::GetCommand() const { return _command.get(); }

ActionResult RunState::Run(const TfType &type) {
  Context &ctx = GetContext();
  auto action = ActionRegistry::CreateAction(type);
  std::string label = ActionRegistry::GetActionLabel(type);
  if (!_tracker) {
    _tracker = std::make_unique<LayerTracker>(GetValidStage(ctx));
  }

  if (_tracker->IsRecording()) {
    if (!action->IsRecorded()) {
      TF_RUNTIME_ERROR("%s cannot run in another action", label.c_str());
      return ActionResult::Failed;
    }
    return action->Execute(ctx);
  }

  // A new action ends the last run.
  _action.reset();
  _command.reset();
  if (!action->IsRecorded()) {
    return action->Execute(ctx);
  }

  _tracker->Start();
  const ActionResult result = action->Execute(ctx);
  auto [diff, missed] = _tracker->Stop();
  _action = std::move(action);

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
    _command = std::make_shared<DiffCommand>(std::move(diff), std::move(label));
    ctx.Get<CommandState>().GetCommandStack().PushCommand(_command);
  }
  return result;
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::RunState)
