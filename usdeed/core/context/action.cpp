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

#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <algorithm>
#include <memory>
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

// A NaN is not within any limit.
[[nodiscard]] bool IsWithin(const VtValue &value, const Limits &limits) {
  if (!limits.min && !limits.max) {
    return true;
  }
  const VtValue number = VtValue::Cast<double>(value);
  if (number.IsEmpty()) {
    return false;
  }
  const auto got = number.UncheckedGet<double>();
  return (!limits.min || got >= *limits.min) &&
         (!limits.max || got <= *limits.max);
}

// The type and the hard limits of one value. An error says what is wrong.
[[nodiscard]] bool IsValid(const VtValue &value, const Parameter &parameter,
                           const std::string &label) {
  if (value.GetTypeid() != parameter.value.GetTypeid()) {
    TF_RUNTIME_ERROR(
        "%s: %s is a %s, not a %s", label.c_str(), parameter.name.GetText(),
        parameter.value.GetTypeName().c_str(), value.GetTypeName().c_str());
    return false;
  }
  if (!IsWithin(value, parameter.hard)) {
    TF_RUNTIME_ERROR("%s: %s is out of range", label.c_str(),
                     parameter.name.GetText());
    return false;
  }
  return true;
}

// The names, the types, and the hard limits of the values of a caller.
[[nodiscard]] bool AreValid(const ParameterValues &values,
                            const std::vector<Parameter> &parameters,
                            const std::string &label) {
  return std::ranges::all_of(values, [&](const auto &item) {
    const auto &[name, value] = item;
    const auto found = std::ranges::find(parameters, name, &Parameter::name);
    if (found == parameters.end()) {
      TF_RUNTIME_ERROR("%s has no parameter %s", label.c_str(), name.GetText());
      return false;
    }
    return IsValid(value, *found, label);
  });
}

void Set(Parameters &params, const ParameterValues &values) {
  for (const auto &[name, value] : values) {
    params.Set(name, value);
  }
}

// The defaults, then Prepare(), then the values of the caller.
[[nodiscard]] Parameters
FirstParameters(Context &ctx, ActionBase &action,
                const std::vector<Parameter> &parameters,
                const ParameterValues &values) {
  Parameters params;
  for (const Parameter &parameter : parameters) {
    if (parameter.requirement == Requirement::Optional) {
      params.Set(parameter.name, parameter.value);
    }
  }
  action.Prepare(ctx, params);
  Set(params, values);
  return params;
}

// The values that Execute() gets: each parameter has one, also the required
// ones, and it is valid, also when Prepare() set it.
[[nodiscard]] bool AreComplete(const Parameters &params,
                               const std::vector<Parameter> &parameters,
                               const std::string &label) {
  return std::ranges::all_of(parameters, [&](const Parameter &parameter) {
    if (!params.Has(parameter.name)) {
      TF_RUNTIME_ERROR("%s needs a value for %s", label.c_str(),
                       parameter.name.GetText());
      return false;
    }
    return IsValid(params.GetValue(parameter.name), parameter, label);
  });
}

} // namespace

ActionState::ActionState(Context &ctx) : ContextStateBase(ctx) {}

ActionState::~ActionState() = default;

const CommandStack &ActionState::GetCommandStack() const { return _commands; }

ActionResult ActionState::Run(const TfType &type,
                              const ParameterValues &values) {
  Context &ctx = GetContext();
  const auto action = ActionRegistry::CreateAction(type);
  const std::vector<Parameter> parameters = action->GetParameters();
  std::string label = ActionRegistry::GetActionLabel(type);
  if (!AreValid(values, parameters, label)) {
    return ActionResult::Failed;
  }
  const Parameters params = FirstParameters(ctx, *action, parameters, values);
  if (!AreComplete(params, parameters, label)) {
    return ActionResult::Failed;
  }
  if (!_tracker) {
    _tracker = std::make_unique<LayerTracker>(GetValidStage(ctx));
  }

  if (_tracker->IsRecording()) {
    return action->Execute(ctx, params);
  }

  _tracker->Start();
  const ActionResult result = action->Execute(ctx, params);
  auto [diff, missed] = _tracker->Stop();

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
