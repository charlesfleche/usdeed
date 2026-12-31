# ADR 0005: undoable actions

Accepted on 2026-12-27, changed on 2026-12-29. Feature: #115. Details: `docs/plans/PLAN-0115-undoable_actions.md`.

## Problem

The user must be able to undo each action. The author of an action must not write code for undo.

## Decision

- An **action** edits the stage with normal USD or Sdf calls.
- A **state delegate** on each layer records the old values before each edit.
- One action makes **one undo entry**, with the old and new values of all its layers.
- The action holds its **parameters**. Its result says if it is done, if the user can adjust it, or if it needs input.
- The user can change the parameters of the **active action**, the last one. It keeps one undo entry.

## Challenges

| Question | Answer |
|---|---|
| Can we use the notice `LayersDidChange`? | Not alone. It arrives after the edit. It does not give the content of a removed prim, or the values of time samples. We use it to find edits that we missed. |
| Is one recorder for each layer too much? | No. A recorder adds about 78 bytes to a layer of 3 KB. `UsdStage` also registers a listener on each layer. |
| How do we find new layers? | On `ObjectsChanged`, we compare `GetUsedLayers()` with our list. An edit of another layer is not recorded: the action then has no undo entry. |
| What if the edit target changes? | It has no effect. Each layer has its recorder. |
| Can undo crash? | A list of reverse operations crashed in a test. We store old and new values, and check them before we change the layer. If they do not match, we remove the undo entry. |
| What do new parameters do? | `Execute` runs again on its last result, and the action changes it in place. Blender undoes and runs again, but the notices of the stage make this expensive for us. |
| Who decides which UI an action needs? | The action, with its result. The caller does not know. |
| How do we merge the undo entries? | The active action knows its entry. We need no session id. |
| Can `CanExecute` load a plugin? | Only when the user clicks. Load on demand has priority. |
| Where is the selection? | In the session layer. The user can undo it. |

## Consequences

- We remove the command registry.
- A layer can have only one delegate. If a plugin replaces ours, we can only show a warning.
- Some layers read their data from disk on demand. If their full content changes, the action has no undo entry.
- A script that adds many prims one by one is slow on a scene with thousands of layers. An `SdfChangeBlock` prevents this.

## Open questions

- How do tools and 3D widgets start and stop?
- What do we do with edits from other users or processes?
- How does an external plugin use the stage? `usdeedCore` exports nothing today.
