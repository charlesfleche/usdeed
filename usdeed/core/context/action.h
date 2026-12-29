#pragma once

#include "usdeed/core/undo/diff.h"
#include "usdeed/core/undo/tracker.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/state.h>

#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

// ActionBase::CanExecute() of an action of `type`, for the UI. It does not load
// a plugin: true when the one of the action is not loaded yet.
[[nodiscard]] bool CanExecute(Context &ctx, const PXR_NS::TfType &type);

// Runs the actions of a context, and holds its history. Only this class pushes,
// undoes, and redoes: outside, the stack is const.
class ActionState final : public ContextStateBase {
public:
  explicit ActionState(Context &ctx);
  ~ActionState() override;

  // Run(), Update(), Undo(), and Redo() return a failure with its reason. From
  // outside an action, they also report it, as one error. In an action, they do
  // not: the outer one gets the result and decides.

  // Runs a new action of `type`. Its edits are one entry of the undo stack, or
  // none when nothing changed, or when an edit was not recorded.
  //
  // `values` are some of the parameters of the action: it gets the others from
  // their defaults and from Prepare(). A wrong name, type, or value outside of
  // the hard limits, also from Prepare(), or a required value that is missing,
  // is Failed, and nothing changes. With a wrong value of
  // `values`, the last run goes on too: Update() can still change it.
  //
  // In another action, the edits are a part of the run of the outer one, which
  // gets the result and decides: after a Failed or Cancelled inner action, its
  // edits stay unless the outer one does not return Success either.
  ActionResult Run(const PXR_NS::TfType &type,
                   const ParameterValues &values = {});

  // Changes some values of the last run, and keeps its one entry of the undo
  // stack. The action does it in place, or the run is rolled back and executed
  // again. The values are checked as in Run().
  //
  // The last run ends when an other one starts, and on Undo() and Redo(). Then,
  // and in an action, the result is Failed, and nothing changes. It is also the
  // result when the layers changed since the run. A run that failed, was
  // cancelled, missed an edit, or called Undo() or Redo() cannot be updated.
  //
  // After a Failed or Cancelled update, the result and the values are the ones
  // from before. An update after which the run changes nothing keeps its entry.
  ActionResult Update(const ParameterValues &values);

  // Undoes or redoes one entry of the stack, with Success, also when there is
  // none, or when the layers changed and the entry was removed with a warning.
  //
  // In an action, only before its first edit: else Failed, and nothing
  // changes. What they edit is not a part of the run, and they stay
  // when the run is rolled back.
  //
  // Do not call them in an SdfChangeBlock in an action: the result is then a
  // warning, and no undo entry.
  ActionResult Undo();
  ActionResult Redo();

  [[nodiscard]] const CommandStack &GetCommandStack() const;

  // The last run, which Update() changes.
  struct RunInfo final {
    // Each run has its own, from 1.
    std::uint64_t number;
    PXR_NS::TfType type;
    std::string label;
    std::vector<Parameter> parameters;
    Parameters values;
  };
  // Null when there is no run to update.
  [[nodiscard]] const RunInfo *GetLastRun() const;
  // Ends the last run: Update() is then refused. Nothing in an action.
  void EndRun();

  // The required parameters that neither Prepare() nor `values` give a value:
  // Run() would fail.
  [[nodiscard]] std::vector<Parameter>
  GetMissingParameters(const PXR_NS::TfType &type,
                       const ParameterValues &values);

private:
  ED_DISABLE_COPY_AND_ASSIGN(ActionState);

  // What Update() needs. Defined in action.cpp.
  struct LastRun;

  // Adds what a run changed to its entry, and pushes the entry if the run had
  // none yet.
  void Keep(LastRun &run, LayersDiff diff);

  // Undo() and Redo().
  ActionResult Step(Direction direction);

  CommandStack _commands;
  // Made at the first run: it attaches to each layer of the stage, which the
  // start of the app must not pay for.
  std::unique_ptr<LayerTracker> _tracker;
  // Null when there is no run to update.
  std::unique_ptr<LastRun> _last;
  // The current run called Undo() or Redo().
  bool _stepped = false;
  // The runs that could be updated.
  std::uint64_t _runs = 0;
};

ED_NAMESPACE_CLOSE_SCOPE
