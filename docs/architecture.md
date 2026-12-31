# Architecture

This page gives the requirements and the main concepts of usdeed. The decisions are in [`adr/`](adr/README.md).

usdeed is a proof of concept. It does not meet all the requirements yet. Each "Today" line says where the code is now. Update it when the code changes.

## Requirements

### Free software

The project can be entirely developed with FLOSS software. Proprietary applications and services are OK only if they are optional and can be migrated away.

Today:

- The normal build does not use Dear ImGui Test Engine, whose license is not an OSI license. The UI tests and `tools/check.sh` do use it ([ADR 0004](adr/0004-optional-ui-test-engine.md)).
- The project uses GitHub and Claude, which are proprietary, for issues, reviews, and development. The build does not need them. No document says how to migrate away from them.

### No login

No login to any service is required to develop or run the application. A user can get the code, build it, and run it without ever logging into a third-party service.

Today: the build and the application ask for no login. CMake downloads Dear ImGui from a public GitHub URL, so the first configuration needs the network. The issue and pull request workflow of `CLAUDE.md` needs a GitHub account.

### Simplicity

Runtime dependencies are minimal. Use what OpenUSD provides (threading, plugins, notifications, and so on) as much as possible. Embed third-party libraries as needed (GUI, network, and so on).

Today: see [ADR 0003](adr/0003-openusd-first.md). The project code uses the plugins, types, and notices of OpenUSD. It has no threading or network code yet.

### Speed

The application is fast to open and fast to operate. Long operations give regular feedback to the user. `README.md` sets a target: a time to first pixel below Kitware F3D.

Today:

- No test or script measures the time to first pixel.
- Long operations give no feedback. An action runs on the main thread, inside the drawing of the Actions panel. The window does not update until it returns.

### Extensibility

Developers can customize the application easily. Use USD concepts as much as possible, so that the code can move more easily to another USD application.

Today:

- A plugin can declare new types in its `plugInfo.json` ([ADR 0001](adr/0001-plugins-with-plug-and-tftype.md)).
- The selection is a USD collection on the `/Selection` prim of the stage.
- There is no install rule, so there is no supported way to build a plugin outside this repository.

### Modularity

This follows from speed and extensibility. The application is a tiny core and plugins. A feature has a loading cost only when it is explicitly needed. For example, a non-interactive session loads no UI library, and a session without network loads nothing related to networks.

Today: not met. There is no non-interactive session: the application needs a display. See [ADR 0002](adr/0002-tiny-core-and-plugins.md). There is no network code.

### AI agents and humans

The development environment gives agents a fast feedback loop. It gives humans complete documentation, for developers and for users.

Today:

- Agents have build presets, CTest tests, `tools/check.sh`, and `tools/offscreen.sh`, which runs the application without a real display (see `CLAUDE.md`).
- The developer documentation is this folder, `README.md`, and `CLAUDE.md`. There is no user documentation.

### Other constraints

`README.md` also asks for Linux, macOS, and Windows, and for no required Python. Today the code runs only on Linux. The project code uses no Python.

## Concepts

All the extension types are in `usdeed/base`. The default implementations are in the `usdeedCore` plugin, in `usdeed/core`. The executable, in `usdeed/bin`, registers the plugin, loads it, and runs the systems.

| Concept | What it is |
|---|---|
| Plugin | A library and its `plugInfo.json`, found by OpenUSD `Plug`. |
| System | Code that runs once in each iteration of the main loop. The UI is a system. The loop stops when a system asks for it. |
| Panel | One window of the UI. |
| Context | The state of one editing session. The `ContextManager` holds the current one, and changes it only between two iterations. |
| Context state | Typed data in a context, such as the stage or the selection. It is made at its first use. |
| Action | An operation that the user starts on a context. |
| Command | An operation that can be undone and redone. Each context can hold a `CommandStack` of them. |

`ActionState`, in `usdeed/core`, runs each action and records its edits. It pushes one command for them, so the user can undo them, only if the action succeeds, changes something, and all its edits were recorded.

The rules to add a type are in the "Architecture" section of `CLAUDE.md`.
