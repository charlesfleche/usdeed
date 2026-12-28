#pragma once

#include "usdeed/core/undo/diff.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/state.h>

#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <memory>

ED_NAMESPACE_OPEN_SCOPE

class LayerTracker;

// Runs the actions of a context, and holds its history. Only this class pushes,
// undoes, and redoes: outside, the stack is const.
class ActionState final : public ContextStateBase {
public:
  explicit ActionState(Context &ctx);
  ~ActionState() override;

  // Runs a new action of `type`. Its edits are one entry of the undo stack, or
  // none when nothing changed, or when an edit was not recorded.
  //
  // `values` are some of the parameters of the action: it gets the others from
  // their defaults and from Prepare(). A wrong name, type, or value outside of
  // the hard limits, also from Prepare(), or a required value that is missing,
  // is Failed, with an error, and nothing changes.
  //
  // In another action, the edits are a part of the run of the outer one, which
  // gets the result and decides: after a Failed or Cancelled inner action, its
  // edits stay unless the outer one does not return Success either.
  ActionResult Run(const PXR_NS::TfType &type,
                   const ParameterValues &values = {});

  // Undoes or redoes one entry of the stack, with Success, also when there is
  // none, or when the layers changed and the entry was removed with a warning.
  //
  // In an action, only before its first edit: else Failed, with an error, and
  // nothing changes. What they edit is not a part of the run, and they stay
  // when the run is rolled back.
  //
  // Do not call them in an SdfChangeBlock in an action: the result is then a
  // warning, and no undo entry.
  ActionResult Undo();
  ActionResult Redo();

  [[nodiscard]] const CommandStack &GetCommandStack() const;

private:
  ED_DISABLE_COPY_AND_ASSIGN(ActionState);

  // Undo() and Redo().
  ActionResult Step(Direction direction);

  CommandStack _commands;
  // Made at the first run: it attaches to each layer of the stage, which the
  // start of the app must not pay for.
  std::unique_ptr<LayerTracker> _tracker;
};

ED_NAMESPACE_CLOSE_SCOPE
