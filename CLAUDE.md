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

A Feature issue without Tasks is the first draft of a feature idea. The maintainer writes a rough outline in it. Then the maintainer starts `/do <feature number>`, and makes the plan with Claude in an interactive session (see `.claude/skills/do/planning.md`). In a background session, the questions and the answers are comments on the Feature issue.

The session writes the plan in `docs/plans/PLAN-<feature>-<short_description>.md` on the Feature branch. `<feature>` is the number of the Feature issue with four digits, for example `PLAN-0004-poc_cleanup.md`. Then it creates a sub-issue of type Task in the Feature issue for each step of the plan, and opens a draft pull request from the Feature branch to `main`. Another session does the implementation.

### Implementation

The maintainer starts the implementation of an issue with `/do <issue number>` (see `.claude/skills/do/SKILL.md`). The maintainer reviews all the code, so the work is grouped in few pull requests:

- **Feature**: all its Tasks are done on the Feature branch, one Task in each session. One pull request resolves the Tasks and the Feature. It is a draft from the start, so that the maintainer can comment on it, and becomes ready when all the Tasks are done.
- **Bugs without a parent Feature**: the maintainer sets each one to "Todo". `/do bugs` fixes them together in one pull request, when there is no other work.
- **Task without a parent Feature**: one pull request.

Each round of work has the same steps: local commits, code and security reviews by agents, reorganization of the local commits, push, review by the maintainer. A request for changes starts a new round.

Questions about a Task or a Bug are comments on its issue. General questions about a Feature are comments on the Feature issue.

### Commits

The maintainer reads a pull request one commit at a time. Write the commits as a teacher who explains software development to a beginner. The goal is one commit for each Task or Bug, or more if this makes the review easier. The message says why: the problem, the solution, each new C++ feature, and each change of the architecture. "Commits" in `.claude/skills/do/SKILL.md` has the details.

A commit that is on GitHub never changes: no rebase, no amend, no forced push. Reorganize the commits before the push. After it, add new ones.

### Models

Opus does the planning and the reviews. Sonnet writes the code. In a background session, Sonnet also directs the work of `/do`: `run.py` chooses the model. In a terminal, it is the model of the session.

### Scope

A pull request does only what its issues ask.

- If you find a problem outside the issues, do not fix it in the pull request. Create a Bug issue for it, and leave it in the backlog. List the new issue in the pull request.
- Fix it in the pull request only if an issue cannot be implemented without the fix. Then explain why in the pull request.

### Branches and worktrees

Never work in the main clone at `/home/charles/src/usdeed`. The maintainer uses it for experiments, and it must stay clean.

Background sessions start in a separate clone. Its worktrees are in `/home/charles/src/usdeed-worktrees` too. A worktree there can belong to the other clone: use it with `git -C`, and do not create it again.

Branch names:

- Task or Bug without a parent Feature: `<number>-<short-name>`. It starts from `main` and merges into `main`.
- Feature: `dev/<feature>-<short-name>/main`. It starts from `main` and merges into `main`.
- Batch of Bugs: `bugs/<date>`. It starts from `main` and merges into `main`.

A Task of a Feature has no branch of its own. An older Task can have one, `dev/<feature>-<short-name>/<task>-<short-name>`, with a pull request to the Feature branch: finish it there.

When you start work on an issue:

1. Create the remote branch from the issue, so that GitHub links them: `gh issue develop <number> --name <branch> --base main`. A batch of Bugs has no such link: its branch is local until the first push.
2. Fetch the branch and make a worktree for it: `git fetch origin <branch>`, then `git worktree add /home/charles/src/usdeed-worktrees/<branch> <branch>`.
3. Do all the work in that worktree.
4. Push when the work is complete and reviewed, open the pull request from that branch, and write a `Closes #<number>` line in it for each issue.
5. Before you stop, leave a comment on the pull request with the context that another agent needs to continue the work.

The maintainer does not merge by hand: an approval of the maintainer merges the pull request (see `tools/githubhooks/README.md`). "Request changes" asks for more work. `/do` never merges. A pull request to `main` is merged with squash: a Feature is one commit on `main`, and so is a batch of Bugs. The message of this commit has the messages of all the commits of the pull request.

To fix a conflict with `main`, merge `origin/main` into the branch. Rebase the branch only if none of its commits is on GitHub.

Never push to `main`. When a pull request is closed or merged, the hook removes its worktree from the clone of the background sessions. Remove a worktree of the main clone yourself.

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
- `usdeed/core`: plugin module `usdeedCore.so`. It holds the default systems, panels, actions, and context states. It links ImGui, Hydra, and `usdImaging`.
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

- The compiler warnings are on, but `-Werror` is off.
