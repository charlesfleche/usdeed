# Plan: undoable actions

Feature: #115

The discussion behind the decisions is in `docs/adr/0005-undoable-actions.md`.

## Goal

The user starts an action, for example from a button. The action edits the stage with normal USD or Sdf calls, and has no code for undo. The editor records the edits, and the user can undo and redo them. An action can have parameters, which the user can change after it ran, without a new entry in the undo stack.

A plugin author writes one small class for a new action.

This is a prototype. The maintainer approved this plan on 2026-12-27, after an interactive session. A second session, on 2026-12-29, changed the actions and their parameters: Tasks 14 to 16 replace a part of what Tasks 7, 8, 12, and 13 made.

## Concepts

| Concept | Role | Library |
|---|---|---|
| Action | What the user starts: a name, a description, parameters, and the code that edits the stage | `usdeed_base` |
| Active action | The last action, while the user can still change its parameters: its object, its last result, and its undo entry | `usdeedCore` |
| Recorder | The state delegate of one layer. It reads the old values before each edit | `usdeedCore` |
| Diff | The old and the new values of all that an action changed, in all the layers | `usdeedCore` |
| Command | One entry of the undo stack. The command of an action holds its diff | `usdeed_base` |

A Tool, such as a transform widget, is a separate concept, for later. During a drag, it will set the parameters of the active action and execute it again. At the release of the mouse, it will release the action.

## Design decisions

### Record the edits

- **A state delegate records the edits.** OpenUSD calls the `SdfLayerStateDelegateBase` of a layer before each edit, also in an `SdfChangeBlock`, and then does the edit itself. Our delegate reads the old value at that moment. `SdfLayer::SetStateDelegate` replaces the default delegate of the layer, which only holds the "dirty" flag, so ours must hold this flag too.
  - Rejected: `SdfNotice::LayersDidChange` alone. It comes after the edit. It has no values for time samples, and nothing about the content of a removed prim.
  - Rejected: a copy of each layer. It uses much more memory.
  - Rejected: undo code in each action.
- **Each layer that the stage uses has a recorder.** On `UsdNotice::ObjectsChanged`, the tracker compares `UsdStage::GetUsedLayers()` with its list, and adds and removes layers. This finds references, payloads, variants, and sublayers. The edit target does not matter: the delegate is on the layer that gets the edit.
  - React also to a change of the sublayers: the notice for an empty sublayer has no resynced path.
  - The cost is about 0.8 µs for each layer, on each structural change. An `SdfChangeBlock` sends one notice for all its edits. Do not optimize more for now.
  - Rejected: `SdfLayer::GetLoadedLayers()` before each action. It costs about 1 s for a million layers.
- **Only the layers that the stage uses are tracked.** An action has no way to add another one: none needs it. An edit of another layer is found as missed.
- **The tracker is a plain class**, `LayerTracker`, made at the first run: it attaches to each layer of the stage, which the start of the app must not pay for.
- **`LayersDidChange` finds the edits that were missed.** If a run edits a layer without a recorder, or if the content of a streamed layer is replaced, the changes stay, the editor prints a warning, and the run adds no undo entry. A partial undo is worse than none.

### Undo and redo

- **A diff, not a list of reverse operations.** For each layer, path, and field, the diff keeps the first old value and the last new value. A merge of two diffs is then simple, and a long drag stays small.
  - Rejected: replay of reverse operations. OpenUSD removes the last child of a prim, whatever its name: the replay crashed when another prim was added after the action.
  - The cost: the undo of a rename is a delete and a create.
- **Undo never crashes and is never partial.** It first checks that all the current values are the new values of the diff. If one is not, it changes nothing, the command becomes obsolete, and the editor prints a warning. `CommandStack` then removes it, and the commands after it. Redo does the same with the old values. The check is strict: another child in the same parent is enough to fail. Collaboration can need a softer check later.
- **One context state, `ActionState`**, runs the actions, and holds the undo stack. Outside, the stack is read only: with parameters, a call to `Undo()` on the stack could let the dialog update an action that is already undone.
- **Undo does not record itself.** `Undo` and `Redo` are actions, which call `ActionState`. During a run without an edit yet, `ActionState` stops the record, undoes or redoes, and starts a new one. After an edit, or a missed edit, it refuses. So the recorder needs no replay mode.
- **The undo entry holds the layer.** The recorder never has a strong reference to its layer: it is a cycle, and the layer would never be destroyed.

### Actions

- **The action knows all about itself.** It holds its parameters, and its result says what comes next. A caller makes the action, sets its parameters, and gives it to `ActionState::Run`. It does not say which UI the action needs.
  - Before, the state of a run was in `ActionState`, in `DialogState`, and in the caller. `Prepare`, `Update`, `CanUpdate`, `GetQuestion`, `Requirement`, `ParameterValues`, `Parameters`, `DialogState`, and `DialogMode` go away.
- **`Execute` returns a struct**: a status, and a message for `NeedsInput` and `Failed`. A USD error alone does not roll back.

  | Status | Edits of this `Execute` | In the UI | For a script |
  |---|---|---|---|
  | `Done` | Kept | No panel | Success |
  | `Adjustable` | Kept | The panel: each change of a parameter executes again | Success |
  | `NeedsInput` | None: an edit is rolled back, with an error | The panel, with the message: its "Run" button executes again | An error: the result is the error, and nothing is posted |
  | `Failed` | Rolled back, with an error | An open panel stays, with the message | An error |
  | `Cancelled` | Rolled back, without a message | The panel closes | It stops |

  - Rejected: flags, which allow combinations without a meaning, such as failed and done.
  - `NeedsInput` and `Adjustable` are not the same: an execution at each change would save a file at each key press in its path.
- **`ActionState` holds the active action.** `Run` takes the ownership of an action, and executes it once. After `Adjustable` or `NeedsInput`, it becomes the active action. `RunActiveAction` executes the active action again. The panel shows the active action, and nothing else tells it to open.
  - The active action is released after `Done` or `Cancelled`, when its panel closes, on undo or redo, at the start of another action from outside (a selection is an action too), also if that one fails, and when an edit from outside changed what it edited.
  - After a first `Execute` that failed, nothing becomes active.
  - An action that runs in another one never becomes active: the outer one gets its result.
  - An action that called `Undo` or `Redo`, or that missed an edit, never becomes active.
- **`Execute` runs again on the result of the last one.** The editor does not roll back before. The action keeps in its members what it needs to change its result.
  - Rejected: a roll back before each `Execute`, as Blender does. The author has less to write, but the notices and the recomposition of the stage are expensive.
  - The rule: the result is the same as one `Execute` of a new action with the same values, on the first stage. A test checks it for each action that returns `Adjustable`.
  - The rule: an action changes its members only when nothing can fail any more. After `Failed`, the editor rolls back the edits of this `Execute` only, the last result stays, and the action stays active. The parameters keep the values of the user, and the panel its kind (`Adjustable` or `NeedsInput`).
  - If the roll back is not complete, or if an edit was missed, the action is released: its members can be wrong.
- **All the edits of the active action are one undo entry.** It is the session of the undo: each `Execute` merges its edits in the entry. The entry comes with the first edit. An entry that becomes empty stays: the stack has no way to remove one.
  - Rejected: an id on each command, as in `QUndoCommand`, with an RAII object that gives the id. Only the active action merges, and it knows its entry. Several actions in one entry can need more, later.
  - The release of the mouse does not end it. Undo removes all the result. Redo restores the last version, without the panel.
- **An edit is recorded only during an `Execute`.** Nothing stays open between two frames.
- **`CreateAction` returns null** for a type that is not an action.
- **`CanExecute` is static**, and gets only the context. It says if the user can start the action from a button, before any parameter is set. The UI calls it at each frame, so it must not make an action and its parameters.
  - `ActionFactory<T>` calls `T::CanExecute`: the factory is already registered for the `TfType` of the action.
  - Each action must write it, also when it only returns true. `ActionBase` has no default, and a concept on `T` in `ActionFactory` makes a missing or wrong `CanExecute` a compile error.
  - Rejected: a pure virtual function, which gives the same guarantee but needs an object. A default in `ActionBase`: a wrong name would compile, and the default would be used.
  - Rejected: a map in `ActionRegistry` from the `TfType` to the function. It is a second registration of the same type, to keep the same as the first.
  - `Run` does not call it: Activate can run on given prims without a selection. `Execute` checks what it needs, and returns `Failed` with a reason.
- **All the panels are generated** from the parameters. Later, a plugin will register its own UI for an action, apart from the action: `usdeed_base` stays without ImGui.
- **The panel executes after it has drawn all the parameters**: `Execute` can release the action.

### Parameters

- **The names are `TfToken`**, declared by the action with `TF_DECLARE_PUBLIC_TOKENS` in a small header, so that a wrong name does not compile.
- **A parameter is a class**: a name, a text, a `TfType`, optional soft and hard limits, an optional default, which never changes, and a `VtValue`. The setter checks the type, the hard limits, and that a number is not a NaN. A wrong value is refused, with an error.
  - Rejected: `UsdAttribute`, which needs a stage. `plugInfo.json`: the name of an action never loads its plugin, but its parameters can.
  - The enums of the parameters must be registered with `TfType`.
- **A parameter that is not set has its default.** Without a default, its value is empty, and `Execute` decides what to do with it: it returns `NeedsInput`, it sets the value, or, as Select without prims, it does nothing and returns `Done`. A random position is drawn there, and stays the same in each later `Execute`. The parameters of the action are the only place of the values.
- **"Run" sets the values as the panel shows them**: a box that is not checked becomes false. A parameter without a widget stays empty.
- **`usdeed_base` links `vt`**, for `VtValue`. Measure the start before and after. `usdeedCore` already loads `vt` at the start.
- **No memory of the last values** in this prototype.

### Lazy loading

`CanExecute` needs the code of the action. The UI calls it only when the plugin is loaded. Else the action looks available, and the button calls `CanExecute` on the click, before it makes the action.

### Commands

`CommandBase` and `CommandStack` stay. `CommandRegistry`, `REGISTER_COMMAND`, and the Command panel go away: the editor makes the commands, and no type is registered today.

### Selection

- `/Selection` moves to the session layer. A selection is an undoable action, in the same undo stack as the edits.
- Reading the selection never edits the stage. No `/Selection` prim means an empty selection. The first selection makes it.

### Stages

- **New Stage** makes a new context, so the undo history is lost. Its parameter "Discard unsaved changes" is a `bool`, empty by default. If a layer other than a session layer has unsaved changes, and the parameter is not true, the result is `NeedsInput`. Else it is `Done`. So a script cannot lose changes without saying so.
- **Save Stage** never asks for a confirmation. If the root layer has no file and the path is empty, the result is `NeedsInput`. It overwrites an existing file. For a layer in memory, it checks the path, writes the file with `Export`, gives the path to the layer with `SetIdentifier`, then saves it: the stage and the undo history stay. Only `.usda` works: `SetIdentifier` refuses the other formats for a layer in memory. Then `UsdStage::Save` saves the other layers with unsaved changes, also the referenced ones, but not the session layers. The action fails if a layer still has unsaved changes, for example a sublayer in memory: it has no file.

## Out of scope

- A custom UI for an action, or for a type of parameter.
- The transform widget, the tools, and modal operations.
- Python.
- Keyboard shortcuts, and the searchable menu.
- Save of the selection and of the session.
- A second plugin, and italic names for the actions that are not loaded.
- Edits outside an action, and collaboration.
- An export of the states of `usdeedCore`, such as `StageState`, to other plugins: today nobody can link it. The second plugin needs it.

## Tasks

In the order of implementation.

| | Task | Content | After |
|---|---|---|---|
| 1 | #221 Remove the command registry and the Command panel | `CommandBase` and `CommandStack` stay | - |
| 2 | #222 Record the edits of a layer in a diff | The recorder, and check, undo, redo, and merge of a diff | - |
| 3 | #223 Track the layers of the stage | The notices, and the missed edits | 2 |
| 4 | #224 Run actions with undo and redo | One object for each run, the result, the roll back, and the Undo and Redo actions | 1, 3 |
| 5 | #225 Add the Add Sphere action | A fixed radius and a random position | 4 |
| 6 | #226 Add the Add Many Spheres action | In an `SdfChangeBlock` | 4 |
| 7 | #227 Give parameters to the actions | The descriptions, `Prepare`, and `Update` | 5, 6 |
| 8 | #228 Show the parameters in a dialog, and add a demo panel | The variants, and `CanExecute` | 7 |
| 9 | #229 Add the Select action | The session layer, and a click in the hierarchy | 4 |
| 10 | #230 Select a prim with a click in the viewport | | 9 |
| 11 | #231 Add the Activate action | Also in each row of the hierarchy | 9 |
| 12 | #232 Add the New Stage action | With its confirmation | 4 |
| 13 | #233 Add the Save Stage action | With its path | 8 |
| 14 | #242 Give a reason with the result of an action | `ActionResult` is a struct, with a status and a message | 13 |
| 15 | #243 Keep the parameters in the action | The `Parameter` class and its checks, the enums in `TfType`, `Run` takes an action, and `CanExecute` is static. No `Prepare` | 14 |
| 16 | #244 Hold the active action in `ActionState` | `Adjustable` and `NeedsInput`, `Execute` again in place, and the panel. No `Update`, `CanUpdate`, `GetQuestion`, `DialogState`, or `DialogMode` | 15 |

## Facts

Tested with small programs outside the repository, with OpenUSD 26.11.1.

- With a state delegate that keeps reverse operations, undo, redo, and undo again gave the same text of the layer for: USD edits, 1000 spheres in an `SdfChangeBlock`, an activation, a rename, a removed subtree, a cleared time sample, `ImportFromString`, and `Clear`. The same is true for edits in two sublayers, the session layer, and a layer outside the stage.
- The "remove child" operation of the delegate removes the last child, whatever its name.
- A replay after another edit gave errors, and a segmentation fault in one case.
- `SetStateDelegate` keeps the dirty flag, except in an `SdfChangeBlock` after an edit: the layer is then clean, but should be dirty.
- `Clear` and `Reload` of a normal layer go through the delegate. A layer that streams its data replaces it without the delegate.
- No notice tells that a layer was made or opened.
- A recorder costs about 78 bytes and 0.5 µs for each layer. `GetUsedLayers()` took 8 ms with 10,000 layers.
- `SetIdentifier` then `Save` on the root layer of a stage in memory works, and the stage keeps the same layer.

Found during the implementation:

- The schema registry of USD edits anonymous layers of its own when it is made, on its first use. Inside a record, these edits are missed edits: the tracker makes the registry first. Another library that edits a private layer during a run still causes a missed edit.
- A crate layer (`.usdc`) does not store the specs of the targets and the connections, nor `targetChildren` and `connectionChildren`: it computes them from `targetPaths` and `connectionPaths`. A value read before an edit can already be the new one. The check of a diff skips them.
- The path of a variant, `/A{k=on}`, does not have the path of its variant set, `/A{k=}`, as a prefix, although the variant is its child. Do not use `SdfPath::HasPrefix` to find the specs below a spec.
- The stage opens a layer of value clips when it first reads a value there, if the clips have a manifest. It sends no notice.
- OpenUSD sends `SdfNotice::LayersDidChange` before `LayersDidChangeSentPerLayer`, which the stage uses to change its layers.
