# ADR 0001: undoable actions that record their edits

- Status: accepted, not implemented yet
- Date: 2026-12-27
- Feature: #115
- Plan: `docs/plans/PLAN-0115-undoable_actions.md`, with the details and the Tasks

An ADR (Architecture Decision Record) keeps one decision and its reasons. Do not rewrite it when the decision changes: write a new ADR, and set the status of this one to "replaced by".

## Context

The editor needs actions that the user can undo, and that plugin authors can write easily. Later, an artist must be able to run a Python script that edits the stage with USD and Sdf, and undo it without a thought about undo.

The constraints: a fast start, plugins that load on demand, and scenes that can have very many layers.

## Decision

1. The user starts **actions**. An action edits the stage with normal USD or Sdf calls.
2. A **state delegate** on each layer that the stage uses records the old values, just before each edit.
3. One run of an action gives **one undo entry**: a diff with the old and the new values, for all its layers.
4. The user can change the **parameters** after the run. The result stays one undo entry.
5. Undo changes **all or nothing**. If the stage is not as the action left it, the entry is dropped with a warning.

## Challenges

The questions of the discussion, and how each one was answered.

### Can the notices of USD record the edits?

This was the first idea of the README, and it came back in the discussion: `SdfNotice::LayersDidChange` needs nothing on each layer, and its change list has values.

A test printed the change lists. A changed value has its old and its new value. But a time sample has none, and a removed prim has only its path. The notice comes after the edit, so the old data is already lost, and a removal cannot be undone.

The notice is still useful: it finds the edits that the recorders missed.

### Is one recorder for each layer too much?

The worry was a scene with millions of layers. The measures:

- A recorder is about 78 bytes, for a layer of at least 3 KB. It replaces the default delegate of the layer: it is not one more object.
- `UsdStage` already registers a listener on each layer that it uses.
- The slow part is to list the layers, about 1 µs for each. The first design listed all the loaded layers before each action. This was rejected.

### How do we follow the layers that come and go?

No notice names a layer that the stage starts to use. But `UsdNotice::ObjectsChanged` tells when this can happen, and `GetUsedLayers()` then gives the list.

A refresh before each action was proposed, because it is cheaper. The refresh in the notice won: it is simpler, and it also records an action that adds a reference and then edits the new layer.

A script that makes many prims one at a time, in a scene with 10,000 layers, will be slow. An `SdfChangeBlock` avoids it. We accept this for now.

### What if an action changes the edit target?

Nothing special. The edit target only selects the layer that gets the edit, and each layer has its recorder.

### Can undo crash?

Yes, with a list of reverse operations. In a test, a replay after another edit stopped the program: OpenUSD removes the last child of a prim, whatever its name. A diff that is checked before the first change replaced the list.

The check is strict, so it can drop an entry that a person could still undo. Collaboration will need a better answer.

### Run the action again, or update its result?

This was the longest discussion:

1. The first proposal was to undo and run again for each new value. The objection: a sphere should not be made again to change its radius.
2. The second was two steps in one group: make the sphere, then set its parameters. The limit: a parameter such as the number of spheres cannot be set after.
3. Blender does both. Its panel undoes and runs the operator again. A drag of an object edits it in place, from its original position, with one undo entry at the end.

The decision takes both: `Update` runs the action again by default, and an action can override it to edit in place. Both must give the same result, and a test checks this.

Random values are drawn one time, before the first run. Else each new run moves the sphere.

### Who holds the state of a run?

An `Update` must know what `Execute` made. The registry shared one object for each action type. Now each run has its own object, which ends with the run.

### Is a menu entry worth the load of a plugin?

No: loading on demand comes first. `CanExecute` is called only for a loaded plugin. The name of an action is in `plugInfo.json`, and its parameters are in the code.

### Is the selection an edit?

Yes. It is USD data, and it can be undone, in the same stack as the edits. It moves to the session layer, so it is not saved in the file of the user. Later, the session itself must be saved, with many named selections.

## Consequences

Good:

- The author of an action writes no code for undo, and no command class. The command registry goes away.
- The same record will work for Python scripts and for an AI that drives the editor (#184).

Bad:

- We depend on `SdfLayerStateDelegateBase`, a part of OpenUSD that few programs use.
- A layer has only one delegate. A plugin that sets its own stops our record: we can only warn.
- An edit of a layer that the stage does not use needs `Track(layer)`.
- A layer that streams its data can replace it without the delegate. Such an action has no undo entry.
- The undo of a rename is a delete and a create, which is slow for a large hierarchy.
- `usdeed_base` links `vt`.

## Open questions

- Tools and transform widgets: they will use `Update` during a drag, but who starts and ends them is not decided.
- Edits outside an action, from another user or process.
- How a plugin outside `usdeedCore` uses the stage and `Track(layer)`: today `usdeedCore` exports nothing.
- A cheaper way to follow the layers, for scripts on scenes with very many layers.
