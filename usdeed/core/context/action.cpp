// The default check level of cppcheck does not follow all the branches of this
// file. It reports this as a finding, which fails tools/check.sh.
// cppcheck-suppress-file normalCheckLevelMaxBranches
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

#include <pxr/base/plug/plugin.h>
#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <memory>
#include <string>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

// The entry of a run in the undo stack. It becomes obsolete when a layer is not
// as the run, or its undo, left it.
class ActionState::DiffCommand final : public CommandBase {
public:
  DiffCommand(LayersDiff diff, std::string text) : _diff(std::move(diff)) {
    SetText(std::move(text));
  }

  // For the next Execute() of the active action, which merges its edits.
  [[nodiscard]] LayersDiff &GetDiff() { return _diff; }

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

namespace {

// False, with a warning, when not all that changed could be undone.
bool RollBack(LayerTracker::Record &record, const std::string &label) {
  if (!record.diff.Undo() || record.missed) {
    TF_WARN("Some changes of %s cannot be rolled back: they stay",
            label.c_str());
    return false;
  }
  return true;
}

// The one error of a failure. Not for a call in an action: the outer one gets
// the result, and its run reports what it returns.
ActionResult Report(ActionResult result, const std::string &label) {
  if (result == ActionStatus::Failed) {
    TF_RUNTIME_ERROR("%s failed: %s", label.c_str(), result.message.c_str());
  }
  return result;
}

} // namespace

struct ActionState::Held final {
  ActiveAction info;
  // Its entry. Null while it has not edited.
  std::shared_ptr<DiffCommand> command;
};

bool CanExecute(Context &ctx, const TfType &type) {
  // Null for a type that no plugin declares.
  const auto plugin = PlugRegistry::GetInstance().GetPluginForType(type);
  if (static_cast<bool>(plugin) && !plugin->IsLoaded()) {
    return true;
  }
  return ActionRegistry::CanExecute(ctx, type);
}

ActionState::ActionState(Context &ctx) : ContextStateBase(ctx) {}

ActionState::~ActionState() = default;

const CommandStack &ActionState::GetCommandStack() const { return _commands; }

const ActionState::ActiveAction *ActionState::GetActive() {
  // The diff is compared with the layers only after an edit: the panel asks at
  // each frame.
  if (_active && !IsRecording() && _tracker->TakeOutsideEdit() &&
      _active->command && !_active->command->GetDiff().CanUndo()) {
    _active.reset();
  }
  return _active ? &_active->info : nullptr;
}

void ActionState::Release() {
  // In an Execute(), it is in use.
  if (!IsRecording()) {
    _active.reset();
  }
}

bool ActionState::IsRecording() const {
  return _tracker && _tracker->IsRecording();
}

ActionResult ActionState::Run(std::unique_ptr<ActionBase> action) {
  const bool nested = IsRecording();
  if (!action) {
    ActionResult result{.status = ActionStatus::Failed,
                        .message = "there is no action"};
    return nested ? result : Report(std::move(result), "Run without an action");
  }
  Context &ctx = GetContext();
  if (!nested) {
    _active.reset();
    _stepped = false;
  }
  if (!_tracker) {
    _tracker = std::make_unique<LayerTracker>(GetValidStage(ctx));
  }

  // An action in an action runs once, in the record of the outer one: the outer
  // one gets the result and decides, and the edits are a part of its entry. It
  // is never active.
  if (nested) {
    return action->Execute(ctx);
  }

  std::string label = action->GetActionLabel();
  std::shared_ptr<DiffCommand> command;
  bool usable = false;
  ActionResult result = Apply(*action, label, command, usable);
  // A new Execute() would undo or redo once more.
  if (usable && !_stepped &&
      (result == ActionStatus::Adjustable ||
       result == ActionStatus::NeedsInput)) {
    _active = std::make_unique<Held>(
        Held{.info = {.label = std::move(label),
                      .action = std::move(action),
                      .lastExecutionStatus = result.status,
                      .message = result.message},
             .command = std::move(command)});
  }
  return result;
}

ActionResult ActionState::RunActiveAction() {
  if (IsRecording()) {
    return {.status = ActionStatus::Failed,
            .message = "an action cannot run the active action"};
  }
  // It also releases after an edit from outside: the merge and the roll back
  // would lose it.
  if (GetActive() == nullptr) {
    return Report(ActionResult{.status = ActionStatus::Failed,
                               .message = "there is no active action"},
                  "Run of the active action");
  }
  bool usable = false;
  ActiveAction &active = _active->info;
  ActionResult result =
      Apply(*active.action, active.label, _active->command, usable);
  if (!usable || result == ActionStatus::Done ||
      result == ActionStatus::Cancelled) {
    _active.reset();
    return result;
  }
  if (result == ActionStatus::Adjustable ||
      result == ActionStatus::NeedsInput) {
    active.lastExecutionStatus = result.status;
  }
  active.message = result.message;
  return result;
}

ActionResult ActionState::Apply(ActionBase &action, const std::string &label,
                                std::shared_ptr<DiffCommand> &command,
                                bool &usable) {
  _tracker->Start();
  if (command) {
    // The action can have removed one of its layers from the stage.
    for (const auto &layer : command->GetDiff().GetLayers()) {
      _tracker->Add(layer);
    }
  }
  ActionResult result = action.Execute(GetContext());
  LayerTracker::Record record = _tracker->Stop();

  usable = !record.missed;
  if (!result.IsSuccess()) {
    if (result == ActionStatus::NeedsInput && !record.diff.IsEmpty()) {
      TF_RUNTIME_ERROR("%s needs input, but it edited: the edits are rolled "
                       "back",
                       label.c_str());
    }
    usable = RollBack(record, label);
  } else if (!record.missed) {
    Keep(label, command, std::move(record.diff));
  } else if (!command) {
    // No entry to keep whole: as for a first Execute().
    TF_WARN("%s cannot be undone: an edit was not recorded", label.c_str());
  } else {
    // The entry would not hold all of its edits.
    RollBack(record, label);
    return Report(ActionResult{.status = ActionStatus::Failed,
                               .message = "an edit was not recorded"},
                  label);
  }
  return Report(std::move(result), label);
}

void ActionState::Keep(const std::string &label,
                       std::shared_ptr<DiffCommand> &command, LayersDiff diff) {
  if (command) {
    command->GetDiff().Merge(std::move(diff));
  } else if (!diff.IsEmpty()) {
    command = std::make_shared<DiffCommand>(std::move(diff), label);
    _commands.PushCommand(command);
  }
}

ActionResult ActionState::Undo() { return Step(Direction::Undo); }

ActionResult ActionState::Redo() { return Step(Direction::Redo); }

ActionResult ActionState::Step(Direction direction) {
  const bool inRun = IsRecording();
  if (inRun) {
    // The run would hold edits from before and from after the step, and its
    // entry would then be wrong. With an active action, this is its Execute(),
    // and the step would undo or redo its own entry.
    if (_active || !_tracker->IsUntouched()) {
      return {.status = ActionStatus::Failed,
              .message = "an action cannot undo or redo after its "
                         "edits, or when it executes again"};
    }
    // The record is empty: drop it, and start a new one after the step. So what
    // the step edits is not a part of the run.
    static_cast<void>(_tracker->Stop());
    _stepped = true;
  } else {
    _active.reset();
  }
  if (direction == Direction::Undo) {
    _commands.Undo();
  } else {
    _commands.Redo();
  }
  if (inRun) {
    _tracker->Start();
  }
  return {.status = ActionStatus::Done};
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::ActionState)
