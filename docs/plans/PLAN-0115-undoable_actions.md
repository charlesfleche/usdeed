# Plan: undoable actions

Feature: #115

The discussion behind the decisions is in `docs/adr/0001-undoable-actions.md`.

## Goal

The user starts an action, for example from a button. The action edits the stage with normal USD or Sdf calls, and has no code for undo. The editor records the edits, and the user can undo and redo them. An action can have parameters, which the user can change after it ran, without a new entry in the undo stack.

A plugin author writes one small class for a new action.

This is a prototype. The maintainer approved this plan on 2026-12-27, after an interactive session.

## Concepts

| Concept | Role | Library |
|---|---|---|
| Action | What the user starts: a name, a description, parameters, and the code that edits the stage | `usdeed_base` |
| Run | One execution of an action: its action object, its parameter values, and its undo entry | `usdeedCore` |
| Recorder | The state delegate of one layer. It reads the old values before each edit | `usdeedCore` |
| Diff | The old and the new values of all that a run changed, in all the layers | `usdeedCore` |
| Command | One entry of the undo stack. The command of a run holds its diff | `usdeed_base` |

A Tool, such as a transform widget, is a separate concept, for later. It will call `Update` during a drag.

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

- **`Execute` returns an enum**: `Success`, `Failed` (roll back, and report), or `Cancelled` (roll back silently). A USD error alone does not roll back.
- **Each run has its own action object.** `ActionRegistry::GetAction()`, which shares one object, becomes `CreateAction()`. The action can then keep in its members what `Execute` made, for `Update`.
- **`Prepare` is optional.** It sets the first parameter values, once, before the first `Execute`. A random position is drawn there: a later run with the same parameters gives the same result.
- **`GetQuestion` is optional.** It gives the question that the UI asks before the run, or nothing. The action does not draw. New Stage uses it.
- **`CanUpdate` is optional.** False when the values must not change after the run: no dialog then stays open. Save Stage uses it.
- **`Update` is optional.** It applies new parameter values after `Execute`. By default, the editor rolls the run back and calls `Execute` again. An action can override it to edit in place, which is faster.
  - The rule: `Update` gives the same result as a roll back and a new `Execute` with the same values. A test checks it for each action that overrides it.
  - If the new values fail, the editor restores the previous result.
  - An update with a missed edit fails too: the entry would not hold all of it. The missed edit stays.
  - `Update` is `const`, and a new execution uses a new action object: only `Execute` sets members, so a failure leaves no wrong one.
  - A new execution is recorded together with the undo of the old diff. The diff of the update then goes from the previous result to the new one, as for an update in place.
  - A run can be updated after it succeeded, also without an edit: the entry then comes with the first edit. A run whose update removes all its edits keeps its empty entry: the stack has no way to remove one, and an update can fill it again.
  - A run that missed an edit, or called `Undo` or `Redo`, cannot be updated.
  - This is what Blender does: its redo panel runs the operator again, and a drag of an object edits it in place, always from the original position. Take the ideas only: the code of Blender is GPL.
  - Rejected: only the new execution, which makes the object again on each move of a slider. Only an `Update` that each author must write.
- **All the changes of a run are one undo entry.** The run ends when another action starts (a selection is an action too), when its dialog closes, or on undo or redo. The release of the mouse does not end it. Undo removes all the result. Redo restores the last version, without the dialog.
- **An edit is recorded only during a run.** One run lasts for one call of `Execute` or `Update`: nothing stays open between two frames.

### Parameters

- **The names are `TfToken`**, declared by the action with `TF_DECLARE_PUBLIC_TOKENS` in a small header, so that a wrong name does not compile.
- **The values are given to `Run()` and `Update()` by name**, in a map from `TfToken` to `VtValue`. The caller gives only some of them. The author always gets all of them, checked.
  - Rejected: `VtDictionary`, whose keys are text.
- **A parameter is a small description in C++**: a name, a text, a default `VtValue`, and optional soft and hard limits. The type is the type of the default value.
  - Rejected: `UsdAttribute`, which needs a stage. `plugInfo.json`: the name of an action never loads its plugin, but its parameters can.
- **`usdeed_base` links `vt`**, for `VtValue`. Measure the start before and after. `usdeedCore` already loads `vt` at the start.
- **A required parameter without a value** is asked before the action runs.
- **No memory of the last values** in this prototype.

### Lazy loading

`CanExecute` needs the code of the action. The UI calls it only when the plugin is loaded. Else the action looks available, and `CanExecute` is called on the click.

### Commands

`CommandBase` and `CommandStack` stay. `CommandRegistry`, `REGISTER_COMMAND`, and the Command panel go away: the editor makes the commands, and no type is registered today.

### Selection

- `/Selection` moves to the session layer. A selection is an undoable action, in the same undo stack as the edits.
- Reading the selection never edits the stage. No `/Selection` prim means an empty selection. The first selection makes it.

### Stages

- **New Stage** makes a new context, so the undo history is lost. It asks for a confirmation only if a layer other than a session layer has unsaved changes.
- **Save Stage** never asks for a confirmation. It asks for a path only if the root layer has none, in a text field, and overwrites an existing file. For a layer in memory, it checks the path, writes the file with `Export`, gives the path to the layer with `SetIdentifier`, then saves it: the stage and the undo history stay. Only `.usda` works: `SetIdentifier` refuses the other formats for a layer in memory. Then `UsdStage::Save` saves the other layers with unsaved changes, also the referenced ones, but not the session layers. The action fails if a layer still has unsaved changes, for example a sublayer in memory: it has no file.

## Out of scope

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
