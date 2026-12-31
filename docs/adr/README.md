# Architecture decision records

One file for each decision. The requirements that they answer are in [`../architecture.md`](../architecture.md).

| ADR | Decision | Status |
|---|---|---|
| [0001](0001-plugins-with-plug-and-tftype.md) | Plugins use only OpenUSD `Plug` and `TfType` | Accepted |
| [0002](0002-tiny-core-and-plugins.md) | A tiny core, and plugins loaded on demand | Accepted, partly done |
| [0003](0003-openusd-first.md) | OpenUSD first, third-party libraries as needed | Accepted |
| [0004](0004-optional-ui-test-engine.md) | Dear ImGui Test Engine is optional | Accepted |
| [0005](0005-undoable-actions.md) | Actions are undone from the recorded edits of the layers | Accepted |

To add one, copy the sections of an ADR (Status, Context, Decision, Consequences), take the next number, and add a line to the table. To change a decision, write a new ADR, and set the status of the old one to "Replaced by NNNN".
