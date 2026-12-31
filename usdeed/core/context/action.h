#pragma once

#include "usdeed/core/undo/diff.h"
#include "usdeed/core/undo/tracker.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/state.h>

#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <memory>
#include <string>

ED_NAMESPACE_OPEN_SCOPE

// ActionRegistry::CanExecute() for the UI, which asks at each frame. It does
// not load a plugin: true when the one of the action is not loaded yet.
[[nodiscard]] bool CanExecute(Context &ctx, const PXR_NS::TfType &type);

// Runs the actions of a context, and holds its history. Only this class pushes,
// undoes, and redoes: outside, the stack is const.
class ActionState final : public ContextStateBase {
public:
  explicit ActionState(Context &ctx);
  ~ActionState() override;

  // Run(), RunActiveAction(), Undo(), and Redo() return a failure with its
  // reason. From outside an action, they also report it, as one error. In an
  // action, they do not: the outer one gets the result and decides.

  // Runs `action` once. Make it with ActionRegistry::CreateAction(), and set
  // some of its parameters. Its edits are one entry of the undo stack, or none
  // when nothing changed, or when an edit was not recorded. A null action is
  // Failed, and changes nothing.
  //
  // After Adjustable or NeedsInput, it becomes the active action, which
  // RunActiveAction() executes again. It does not when it called Undo() or
  // Redo(), when an edit was not recorded, or when an edit could not be rolled
  // back.
  //
  // In another action, it never becomes active, and the edits are a part of the
  // run of the outer one, which gets the result and decides: after a Failed or
  // Cancelled inner action, its edits stay unless the outer one does not
  // succeed either.
  ActionResult Run(std::unique_ptr<ActionBase> action);

  // Executes the active action again, with its parameters, and keeps its one
  // entry of the undo stack. Without one, or in an action, Failed, and nothing
  // changes.
  //
  // After Failed or NeedsInput, the edits of this Execute() alone are rolled
  // back, and the action stays active. It is released after Done or Cancelled,
  // and when an edit is not recorded or cannot be rolled back.
  ActionResult RunActiveAction();

  // Undoes or redoes one entry of the stack, with Done, also when there is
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

  // The action that the user can still change.
  struct ActiveAction final {
    std::string label;
    // It holds the parameters.
    std::unique_ptr<ActionBase> action;
    // Adjustable or NeedsInput: a Failed Execute() keeps the last one.
    ActionStatus lastExecutionStatus;
    // Of the last Execute().
    std::string message;
  };
  // Null when there is none. It is also released by the start of another action
  // from outside, by Undo() and Redo(), and when an edit from outside changed
  // what it edited.
  [[nodiscard]] const ActiveAction *GetActive();
  // Releases it. Nothing in an action.
  void Release();

private:
  ED_DISABLE_COPY_AND_ASSIGN(ActionState);

  // The entry of a run in the undo stack, and the active action with its
  // entry. Both are defined in action.cpp.
  class DiffCommand;
  struct Held;

  [[nodiscard]] bool IsRecording() const;
  // One Execute() of `action`, recorded: its edits go in `command`, its entry,
  // or are rolled back. `command` is null until there is an entry. `usable` is
  // false when the action cannot be active after it.
  ActionResult Apply(ActionBase &action, const std::string &label,
                     std::shared_ptr<DiffCommand> &command, bool &usable);
  // Adds what an Execute() changed to the entry, and pushes the entry if there
  // was none yet.
  void Keep(const std::string &label, std::shared_ptr<DiffCommand> &command,
            LayersDiff diff);

  // Undo() and Redo().
  ActionResult Step(Direction direction);

  CommandStack _commands;
  // Made at the first run: it attaches to each layer of the stage, which the
  // start of the app must not pay for.
  std::unique_ptr<LayerTracker> _tracker;
  // Null when there is no active action.
  std::unique_ptr<Held> _active;
  // The current run called Undo() or Redo().
  bool _stepped = false;
};

ED_NAMESPACE_CLOSE_SCOPE
