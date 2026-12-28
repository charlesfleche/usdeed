#pragma once

#include "usdeed/core/undo/diff.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/command/base.h>
#include <usdeed/base/context/state.h>

#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <memory>
#include <string>

ED_NAMESPACE_OPEN_SCOPE

// The entry of a run in the undo stack. It becomes obsolete when a layer is not
// as the run, or its undo, left it.
class DiffCommand final : public CommandBase {
public:
  DiffCommand(LayersDiff diff, std::string text);

  void Redo() override;
  void Undo() override;

private:
  LayersDiff _diff;
};

class LayerTracker;

// Runs the actions of a context, and holds the last run.
class RunState final : public ContextStateBase {
public:
  explicit RunState(Context &ctx);
  ~RunState() override;

  // Runs a new action of `type`. Its edits are one entry of the undo stack, or
  // none when nothing changed, or when an edit was not recorded.
  //
  // In another action, the edits are a part of the run of the outer one, which
  // gets the result and decides: after a Failed or Cancelled inner action, its
  // edits stay unless the outer one does not return Success either.
  ActionResult Run(const PXR_NS::TfType &type);

  // The last run. Null before the first one, and after an action that is not
  // recorded. GetCommand() is also null when the run made no entry.
  [[nodiscard]] const ActionBase *GetAction() const;
  [[nodiscard]] const DiffCommand *GetCommand() const;

private:
  ED_DISABLE_COPY_AND_ASSIGN(RunState);

  // Made at the first run: it attaches to each layer of the stage, which the
  // start of the app must not pay for.
  std::unique_ptr<LayerTracker> _tracker;
  std::unique_ptr<ActionBase> _action;
  // Also in the CommandStack.
  std::shared_ptr<DiffCommand> _command;
};

ED_NAMESPACE_CLOSE_SCOPE
