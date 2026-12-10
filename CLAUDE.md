# CLAUDE.md

USDeed (USD Extensible EDitor) is an OpenUSD editor written in C++23. The goals are a fast start, a small core, and plugins that load on demand. The project is a proof of concept (PoC). The "Exploratory project" list in `README.md` is the current roadmap.

## Goals

- Startup speed comes first. The README target is a time to first pixel below Kitware F3D.
- Plugins load on demand, the first time that a session needs one of their types.
- Do not add eager loading, static initialization work, or heavy dependencies to `usdeed/base` or to the startup path. If a change can make the startup slower, say so in the pull request.
- The maintainer wrote the PoC by hand, without AI, to explore the core design. Keep its patterns. Ask before you change the core design.

## GitHub workflow

GitHub issues are the main interface between the maintainer and Claude. Planning, review, and decisions happen in the issues and in the pull requests. The repository uses three issue types: Feature, Task, and Bug.

### Features and plans

A Feature issue without sub-issues is the first draft of a feature idea. The maintainer writes a rough outline in it. Then the maintainer and Claude write a plan together.

1. Write the plan in a new file `docs/plans/AAAA-BBBB-plan_name.md`. `AAAA` is the next plan number, with four digits. `BBBB` is the number of the Feature issue, with four digits.
2. Open one pull request for each new plan.
3. When the maintainer merges the plan pull request, create sub-issues of type Task in the Feature issue, one for each step of the plan.

Use the Opus model to write a plan. Use the Haiku model to create the Task issues from a merged plan.

### Implementation

Do implementation work only in Task and Bug issues. A Feature issue holds the plan and its sub-issues, not code.

The maintainer starts the implementation of an issue with `/do <issue number>` (see `.claude/skills/do/SKILL.md`).

### Scope

A pull request does only what its issue asks.

- If you find a problem outside the issue, do not fix it in the pull request. Create a Bug issue for it, and leave it in the backlog. List the new issue in the pull request.
- Fix it in the pull request only if the issue cannot be implemented without the fix. Then explain why in the pull request.

### Branches and worktrees

Never work in the main clone at `/home/charles/src/usdeed`. The maintainer uses it for experiments, and it must stay clean.

When you start work on an issue:

1. Create the remote branch from the issue, so that GitHub links them: `gh issue develop <number> --name <number>-<short-name> --base main`.
2. Fetch the branch and make a worktree for it: `git fetch origin <branch>`, then `git worktree add /home/charles/src/usdeed-worktrees/<branch> <branch>`.
3. Do all the work in that worktree.
4. Open the pull request from that branch, and reference the issue in it.

Never push to `main`. When a pull request is closed or merged, remove its worktree.

## Build

The build uses CMake and an OpenUSD install. Always build against the most recent OpenUSD install in `~/opt`: the `~/opt/OpenUSD-v<version>` directory with the highest version. To find it, run `ls -d ~/opt/OpenUSD-v*/ | sort -V | tail -1`.

Configure a new build directory:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DUSD_ROOT=<most recent OpenUSD install>
```

Build:

```sh
cmake --build build -j$(nproc)
```

Each worktree has its own `build` directory. A full Debug rebuild takes about 20 seconds on the maintainer machine. `compile_commands.json` at the root is a link to `build/compile_commands.json`, for clangd.

Other dependencies: GLFW 3.4, OpenGL, mold (optional linker). CMake downloads Dear ImGui v1.92.7 with `FetchContent` (see `extern/CMakeLists.txt`).

## Run

```sh
./build/usdeed/bin/usdeed
```

The app opens a GLFW window. It needs a display.

## Tests

There are no tests yet.

## Formatting

Format C++ with `clang-format` (LLVM style, see `.clang-format`). Indent with two spaces (see `.editorconfig`).

## Architecture

All project code is in the `ed` namespace. Use the macros in `usdeed/ed.h` (`ED_NAMESPACE_OPEN_SCOPE`, `ED_NS`, `ED_DISABLE_COPY_AND_ASSIGN`).

The plugin system uses only OpenUSD `Plug` and `TfType`. Each extension type is a `TfType` with a factory. A `REGISTER_*` macro defines the type in a `TF_REGISTRY_FUNCTION`. The plugin `plugInfo.json` declares the same type, so `Plug` can load the library the first time that the type is needed.

Libraries:

- `usdeed/base`: shared library `usdeed_base`. It holds the extension points and their registries. It links only `tf` and `plug`.
- `usdeed/core`: plugin module `usdeedCore.so`. It holds the default systems, panels, actions, commands, and context states. It links ImGui, Hydra, and `usdImaging`.
- `usdeed/bin`: the `usdeed` executable. It registers the plugins and runs the systems.
- `usdeed/scratch`: experiments. They are not in the build.

Extension points in `usdeed/base`:

| Concept | Base class | Registration | Purpose |
|---|---|---|---|
| System | `System` | `TF_REGISTRY_FUNCTION(ED_NS::SystemRegistry)` | Runs once per main loop iteration, for example the UI loop. |
| Panel | `PanelBase` | `REGISTER_PANEL` | Draws one ImGui window. |
| Action | `ActionBase` | `REGISTER_ACTION` | Does an operation on a `Context`. |
| Command | `CommandBase` | `REGISTER_COMMAND` | An undoable operation with `Redo()` and `Undo()`. |
| Context state | `ContextStateBase` | `REGISTER_CONTEXT_STATE` | Typed data in a `Context`, made on first access. |

A `Context` holds the editor state (stage, selection, UI, command stack). `ContextManager` holds the current context and swaps it for the next one between iterations. `CommandStack` holds the undo and redo history.

## Known PoC limitations

Issue #4 (PoC cleanup) tracks the fixes.

- `usdeed/bin/main.cpp` and `usdeed/core/plugInfo.json` contain absolute paths under `/home/charles/src/usdeed`. A build in another directory does not find the plugin.
- The commands in `usdeed/core/command/` are not in `usdeed/core/CMakeLists.txt`. The README lists the split between action and command as work in progress.
- The compiler warnings are on, but `-Werror` is off.
