// The default check level of cppcheck does not follow all the branches of this
// file. It reports this as a finding, which fails tools/check.sh.
// cppcheck-suppress-file normalCheckLevelMaxBranches
#include "usdeed/core/context/action.h"

#include "usdeed/core/context/stage.h"
#include "usdeed/core/undo/diff.h"
#include "usdeed/core/undo/tracker.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/command/base.h>
#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/context/state.h>
#include <usdeed/base/context/stateregistry.h>

#include <pxr/base/plug/plugin.h>
#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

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

  // For an update of the last run, while this entry is the current one.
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

// Sets on `to` the values that `from` has, which has the same parameters.
void CopyValues(const std::vector<Parameter> &from, ActionBase &to) {
  for (const Parameter &parameter : from) {
    to.SetParameter(parameter.GetName(), parameter.GetValue());
  }
}

} // namespace

struct ActionState::LastRun final {
  RunInfo info;
  // The entry of the run. Null while the run has not edited.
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

const ActionState::RunInfo *ActionState::GetLastRun() const {
  return _last ? &_last->info : nullptr;
}

void ActionState::EndRun() {
  // In an Update(), the run is in use.
  if (!_tracker || !_tracker->IsRecording()) {
    _last.reset();
  }
}

ActionResult ActionState::Run(std::unique_ptr<ActionBase> action) {
  Context &ctx = GetContext();
  const bool nested = _tracker && _tracker->IsRecording();
  // The type of the object, not of the pointer.
  const TfType type = action ? TfType::Find(*action) : TfType();
  std::string label =
      action ? ActionRegistry::GetActionLabel(type) : "Run without an action";
  const auto failed = [&](std::string why) {
    ActionResult result = ActionResult::Failed(std::move(why));
    return nested ? result : Report(std::move(result), label);
  };
  if (!action) {
    return failed("there is no action");
  }
  if (!nested) {
    _last.reset();
    _stepped = false;
  }
  for (const Parameter &parameter : action->GetParameters()) {
    if (action->NeedsValue(ctx, parameter)) {
      return failed("there is no value for " + parameter.GetName().GetString());
    }
  }
  if (!_tracker) {
    _tracker = std::make_unique<LayerTracker>(GetValidStage(ctx));
  }

  if (nested) {
    return action->Execute(ctx);
  }

  _tracker->Start();
  ActionResult result = action->Execute(ctx);
  LayerTracker::Record record = _tracker->Stop();

  if (result != ActionStatus::Success) {
    RollBack(record, label);
    return Report(std::move(result), label);
  }
  if (record.missed) {
    TF_WARN("%s cannot be undone: an edit was not recorded", label.c_str());
  } else {
    auto run =
        std::make_unique<LastRun>(LastRun{.info = {.number = ++_runs,
                                                   .type = type,
                                                   .label = std::move(label),
                                                   .action = std::move(action)},
                                          .command = nullptr});
    Keep(*run, std::move(record.diff));
    // A new Execute() would undo or redo once more.
    if (!_stepped && run->info.action->CanUpdate()) {
      _last = std::move(run);
    }
  }
  return result;
}

void ActionState::Keep(LastRun &run, LayersDiff diff) {
  if (run.command) {
    run.command->GetDiff().Merge(std::move(diff));
  } else if (!diff.IsEmpty()) {
    run.command =
        std::make_shared<DiffCommand>(std::move(diff), run.info.label);
    _commands.PushCommand(run.command);
  }
}

ActionResult ActionState::Update(const ParameterValues &values) {
  if (_tracker && _tracker->IsRecording()) {
    return ActionResult::Failed("an action cannot update a run");
  }
  if (!_last) {
    return Report(ActionResult::Failed("there is no run to update"), "Update");
  }
  LastRun &run = *_last;
  const auto failed = [&](std::string why) {
    return Report(ActionResult::Failed(std::move(why)), run.info.label);
  };
  for (const auto &[name, value] : values) {
    // A value cannot be unset after the run: Update() reads them all.
    std::string why = value.IsEmpty()
                          ? "there is no value for " + name.GetString()
                          : run.info.action->WhyNotSet(name, value);
    if (!why.empty()) {
      return failed(std::move(why));
    }
  }
  // An edit from outside: the merge and the roll back would lose it.
  if (run.command && !run.command->GetDiff().CanUndo()) {
    return failed("the layers changed since the last run");
  }
  // To come back to them after a failure.
  const std::vector<Parameter> before = run.info.action->GetParameters();
  for (const auto &[name, value] : values) {
    run.info.action->SetParameter(name, value);
  }

  _tracker->Start();
  std::optional<ActionResult> result = run.info.action->Update(GetContext());
  LayerTracker::Record record = _tracker->Stop();
  std::unique_ptr<ActionBase> again;
  if (!result) {
    // What Update() edited before it gave no result must go first.
    if (!RollBack(record, run.info.label)) {
      CopyValues(before, *run.info.action);
      return failed("the update cannot be rolled back");
    }
    // A new object: a failed Execute() cannot leave a member of the last one
    // wrong.
    again = ActionRegistry::CreateAction(run.info.type);
    CopyValues(run.info.action->GetParameters(), *again);
    // The undo of the old diff is recorded with the new Execute(): the record
    // goes from the previous result to the new one, as for an update in place.
    _tracker->Start();
    if (run.command) {
      // The run can have removed one of its layers from the stage.
      for (const auto &layer : run.command->GetDiff().GetLayers()) {
        _tracker->Add(layer);
      }
      // It can be done: CanUndo() was true, and the roll back keeps it so.
      static_cast<void>(run.command->GetDiff().Undo());
    }
    result = again->Execute(GetContext());
    record = _tracker->Stop();
  }
  // A missed edit: the entry would not hold all of the update.
  if (*result == ActionStatus::Success && !record.missed) {
    Keep(run, std::move(record.diff));
    if (again) {
      run.info.action = std::move(again);
    }
    return *result;
  }
  // Back to the previous result.
  RollBack(record, run.info.label);
  CopyValues(before, *run.info.action);
  if (*result == ActionStatus::Success) {
    return failed("an edit was not recorded");
  }
  return Report(*std::move(result), run.info.label);
}

ActionResult ActionState::Undo() { return Step(Direction::Undo); }

ActionResult ActionState::Redo() { return Step(Direction::Redo); }

ActionResult ActionState::Step(Direction direction) {
  const bool inRun = _tracker && _tracker->IsRecording();
  if (inRun) {
    // The run would hold edits from before and from after the step, and its
    // entry would then be wrong. A run with _last is an Update(), and the step
    // would undo or redo its own entry.
    if (_last || !_tracker->IsUntouched()) {
      return ActionResult::Failed(
          "an action cannot undo or redo after its edits, or in an update");
    }
    // The record is empty: drop it, and start a new one after the step. So what
    // the step edits is not a part of the run.
    static_cast<void>(_tracker->Stop());
    _stepped = true;
  } else {
    _last.reset();
  }
  if (direction == Direction::Undo) {
    _commands.Undo();
  } else {
    _commands.Redo();
  }
  if (inRun) {
    _tracker->Start();
  }
  return ActionResult::Success();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::ActionState)
