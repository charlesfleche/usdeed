# CLAUDE.md

USDeed (USD Extensible EDitor) is an OpenUSD editor written in C++20. The goals are a fast start, a small core, and plugins that load on demand. The project is a proof of concept (PoC). The "Exploratory project" list in `README.md` is the current roadmap.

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

Each round of work has the same steps: local commits, code and security reviews by agents, reorganization of the local commits, push with its checks, review by the maintainer. A request for changes starts a new round.

A pull request that changes the UI has an image before the change and one after (see "Screenshots" in `.claude/skills/do/SKILL.md`).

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
4. Push when the work is complete, reviewed, and passes the checks (see "Checks"), open the pull request from that branch, and write a `Closes #<number>` line in it for each issue.
5. Before you stop, leave a comment on the pull request with the context that another agent needs to continue the work.

The maintainer does not merge by hand: an approval of the maintainer merges the pull request (see `tools/githubhooks/README.md`). "Request changes" asks for more work. `/do` never merges. A pull request to `main` is merged with squash: a Feature is one commit on `main`, and so is a batch of Bugs. The message of this commit has the messages of all the commits of the pull request.

To fix a conflict with `main`, merge `origin/main` into the branch. Rebase the branch only if none of its commits is on GitHub.

Never push to `main`. When a pull request is closed or merged, the hook removes its worktree from the clone of the background sessions. Remove a worktree of the main clone yourself.

## Build

The build uses CMake and an OpenUSD install. Always build against the most recent OpenUSD install in `~/opt`: the `~/opt/OpenUSD-v<version>` directory with the highest version. To find it, run `ls -d ~/opt/OpenUSD-v*/ | sort -V | tail -1`.

GCC 14 and Clang 19 must both build all the code. In a Debug build, each compiler warning is an error (`-Werror`). The warnings of each compiler are in `CMakeLists.txt`.

The presets `gcc` (the normal build), `clang` (with the coverage of LLVM), and `asan` (Clang with ASan and UBSan) of `CMakePresets.json` build in Debug, in `build/gcc`, `build/clang`, and `build/asan`. `clang` and `asan` also build the fuzzer (see "Fuzzing"). They take `USD_ROOT` from the environment, and need CMake 3.21:

```sh
export USD_ROOT=<most recent OpenUSD install>
cmake --preset gcc
cmake --build build/gcc -j$(nproc)
```

Without a preset, configure a new build directory:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DUSD_ROOT=<most recent OpenUSD install>
```

Build:

```sh
cmake --build build -j$(nproc)
```

Each worktree has its own `build` directory. A full Debug rebuild takes about 20 seconds on the maintainer machine. Each build directory has its `compile_commands.json`. For clangd, a `compile_commands.json` at the root (ignored by Git) can be a link to one of them. `/do` makes the link to `build/clang/compile_commands.json`, which also has the UI tests.

Other dependencies: GLFW 3.4, OpenGL, mold (optional linker). CMake downloads Dear ImGui v1.92.7 with `FetchContent` (see `extern/CMakeLists.txt`).

## Run

```sh
./build/usdeed/bin/usdeed
```

The app opens a GLFW window. It needs a display.

A session without a user never starts the app like this. It starts it only with `tools/offscreen.sh`, which runs it in a private headless `sway`, saves an image of the window, and closes the window:

```sh
tools/offscreen.sh /tmp/app.png build/gcc/usdeed/bin/usdeed
```

The script draws with the GPU when the user can open one (`/dev/dri/renderD*`), and with software OpenGL if not. Its first line of output says which one. Use the GPU for the screenshots, for your own tests, and for each measure of a drawing time: software OpenGL gives times that say nothing about the app of the user. To use software OpenGL, for example to check that a bug does not come from the driver, set `OFFSCREEN_SOFTWARE=1`.

The two do not give exactly the same pixels: compare only images that were made in the same way.

The script needs `sway`, `grim`, ImageMagick, and `setpriv`. Its first lines give its options.

## Checks

`tools/check.sh` runs all the checks in parallel: the GCC build with its tests and their runs in valgrind, the Clang build and its tests with their coverage (see "Coverage"), the ASan and UBSan build with its tests and 30 s of fuzzing, the format check, clang-tidy, and cppcheck. It finds the most recent OpenUSD install if `USD_ROOT` is not set. When all the checks pass, and all changes are committed, it writes the tested commit in `build/checked-commit`.

`tools/check.sh static` runs only clang-tidy and cppcheck, also on changes that are not committed. It does not change `build/checked-commit`. The files that clang-tidy passes go to its cache, so the run at the push skips them if their inputs did not change.

clang-tidy is version 22 (`clang-tidy-22`), newer than the Clang of the build: from LLVM 22, it does not analyze the code of the system headers (OpenUSD, ImGui), and is much faster. `--system-headers` brings this analysis back. The format check and the build do not change.

clang-tidy checks each `.cpp` and `.h` file, and cppcheck checks `usdeed/base`, `usdeed/bin`, and `usdeed/core`. Both skip `usdeed/scratch`. All their findings are errors. clang-tidy runs on each header as on a `.cpp`, so each header compiles alone and includes what it uses.

`tools/check.sh` prints the duration of each check, and of clang-tidy on each file that it checked in this run, the slowest first. The checks run in parallel, so each duration depends on the load of the others.

clang-tidy is slow. `tools/check.sh` skips a file that passed before with the same inputs: its content, the content of all the files that it includes (also those of OpenUSD, ImGui, and the system), its compile commands, `.clang-tidy`, `tools/check.sh`, and clang-tidy itself. So the first run after a new clang-tidy, a new OpenUSD install, or a change of `.clang-tidy` or `tools/check.sh` checks all the files. A file with a finding is checked at each run until it passes. New files start first, the largest one before the others. Then come the files that took the longest in their last run.

The passes are in `tidy-cache` in the git folder (`git rev-parse --git-common-dir`), which all the worktrees of a clone share. Delete this folder to check all the files again. The inputs of a file come from `clang-scan-deps`, from the `clang-tools-22` package. A `.cpp` that is not in the CMake build has no known inputs, so it is checked at each run.

To run clang-tidy by hand on all the files, configure the `clang` preset, then run:

```sh
git ls-files -z -- '*.h' '*.cpp' ':!usdeed/scratch' |
  xargs -0 -n 1 -P "$(nproc)" clang-tidy-22 -p build/clang --quiet
```

Fix each finding. To disable a check for one line, use `NOLINTNEXTLINE(<check>)`, or `// cppcheck-suppress <id>` for cppcheck, and write the reason above it. To disable or configure a check for the project, edit `.clang-tidy` and write the reason there. Do this only when the project needs it.

The `pre-push` hook `tools/githooks/pre-push` refuses a push when a check fails. Turn it on once for each clone:

```sh
git config core.hooksPath tools/githooks
```

**Warning:** with this setting, a branch brings its own hooks, and git runs them on a checkout. Never check out the branch of a stranger in this clone or its worktrees. Read it on GitHub, or in a clone without the setting.

The path is relative to the worktree: a branch without `tools/githooks` has no hook, and git says nothing.

The hook skips a push that changes only `docs/`, `*.md`, or `.claude`. It refuses changes that are not committed, and a pushed commit that is not `HEAD`. It does not run the checks again for the commit in `build/checked-commit`. So you can run `tools/check.sh` first, and then push.

Agents do not: the checks are long, so only the hook runs them, at the push. The one exception is `tools/check.sh static`, which the implementer of `/do` runs when the code of a round is complete, before the reviews, and again after the fixes of the reviews. Before the push, an agent builds and runs the tests of what it changes.

Do not use `git push --no-verify`. Only `/do` uses it, after 3 pushes that the checks refused (see "Failed checks" in `.claude/skills/do/SKILL.md`).

## Tests

The tests use CTest, as OpenUSD does. Each test is one program with `TF_AXIOM`, without a test framework. `assert` can be off, so do not use it in a test.

The tests of a library are in its `testenv` folder, for example `usdeed/base/testenv/testCommandStack.cpp`. To add a test, add its name to the list in the `CMakeLists.txt` of the library. The function `ed_add_test` of the root `CMakeLists.txt` builds it. The registries are singletons, so use one program for each subject.

Run the tests after a build:

```sh
ctest --test-dir build/gcc --output-on-failure
```

The tests `testApp.*` start the app with `tools/offscreen.sh` (`usdeed/bin/testenv/testApp.sh`), so on the GPU when there is one. Only `testApp.start.valgrind` always uses software OpenGL: valgrind does not know what the driver of a GPU does with its memory.

`tools/check.sh` runs the tests with both compilers, with ASan and UBSan, and in valgrind (`testApp.ui` runs only in the `clang` and `asan` builds). A test stops after 60 seconds. The `testApp.*` tests that draw the window stop after 180 seconds, and `testApp.start.valgrind` after 300.

### UI tests

The UI tests click in the panels of the app, and check the state of the editor: the stage, the selection, the command stack. They do not check pixels. They use Dear ImGui Test Engine, whose license is not an OSI license: only the CMake option `ED_UI_TESTS` downloads and builds it. The presets `clang` and `asan` turn it on. The `gcc` preset is the normal build.

The tests are in `usdeed/core/testenv/uiTests.cpp`, compiled into `usdeedCore`. One ctest test, `testApp.ui`, runs them all in one start of the app (not in valgrind):

```sh
cmake --preset asan
cmake --build build/asan -j$(nproc)
ctest --test-dir build/asan -R testApp.ui --output-on-failure
```

The app runs the UI tests, then exits, only if the environment variable `USDEED_UI_TESTS` is `1`. A failed check prints the file, the line, and the expression, and the run ends with the list of the failed tests, after the line `Failing tests:`.

To add a test, register it in `RegisterTests`, as the tests there.

- The tests run in the order of their registration, in one app: a test sees the stage and the commands of the tests before it. Make it independent of them.
- Plain text of a panel has no item that the engine can find. Read it with `FrameText(ctx)`, which returns the text of all the panels.
- The engine sends its events to ImGui, not to GLFW. To test a GLFW callback of the app, call it, as the test of the Escape key does.
- `testApp.ui` fails on any error of OpenUSD, also on one that a `TfErrorMark` holds. A test that causes an error on purpose adds its text in `usdeed/bin/testenv/testApp.sh`.
- All the frames of a test are drawn. If a new test makes OpenUSD keep new blocks, ASan reports them: see "ASan and UBSan".

### Coverage

The tests must run each line of `usdeed/base`, `usdeed/core`, and `usdeed/bin`: below 100%, `tools/check.sh` fails, and so does the push. The tests, `extern`, and `usdeed/scratch` do not count, and branches do not count.

To see the missing lines, run `tools/check.sh`. It prints each of them as `<file>:<line>` after the coverage of each file, from the profiles of the tests of the `clang` build.

Add a test that checks what the line does, not one that only runs it. `llvm-cov` cannot ignore a marked line: remove or change a line that no test can run. If that is not possible, ask the maintainer.

A template that no code instantiates has no line to count.

### ASan and UBSan

```sh
cmake --preset asan
cmake --build build/asan -j$(nproc)
ctest --test-dir build/asan --output-on-failure
```

A memory error, a leak, undefined behavior, or a floating-point division by zero fails the test. `ctest` gives ASan the ignore list `tools/lsan.supp`. To run one test program without `ctest`, give it the list:

```sh
LSAN_OPTIONS=suppressions=tools/lsan.supp build/asan/usdeed/base/testContext
```

The default stacks of a leak are fast, but stop early in OpenUSD. When a stack is too short to understand, add `ASAN_OPTIONS=fast_unwind_on_malloc=0` before one of these commands. It is some times slower.

Add a line to the list only for a leak of a library, and write the reason above it. Name the function, not the library.

### Fuzzing

`usdeed/base/testenv/fuzzCommandStack.cpp` is a libFuzzer program. It runs random series of operations on a `CommandStack`, and compares the stack with a simple model after each one. In an input, one byte is one operation: `0` push, `1` push of an obsolete command, `2` undo, `3` redo, `4` the first command becomes obsolete in its next undo or redo (`9` the second, `>` the third).

The saved inputs are in `fuzzCommandStack.inputs`, next to it. The test `fuzzCommandStack` of `ctest` runs them, in the `clang` and `asan` builds. `tools/check.sh` also runs 30 s of new inputs. It keeps them in `build/asan/fuzz/corpus`, and writes an input that fails in `build/asan/fuzz`.

To start a longer run, here of one hour:

```sh
cmake --preset asan
cmake --build build/asan -j$(nproc)
mkdir -p build/asan/fuzz/corpus
LSAN_OPTIONS=suppressions=tools/lsan.supp build/asan/usdeed/base/fuzzCommandStack \
  -max_total_time=3600 -max_len=256 -timeout=10 -artifact_prefix=build/asan/fuzz/ \
  build/asan/fuzz/corpus usdeed/base/testenv/fuzzCommandStack.inputs
```

Each input that fails becomes a saved input. Make it smaller, and give it a name that says what it does:

```sh
LSAN_OPTIONS=suppressions=tools/lsan.supp build/asan/usdeed/base/fuzzCommandStack \
  -minimize_crash=1 -max_total_time=30 -artifact_prefix=build/asan/fuzz/ \
  -exact_artifact_path=usdeed/base/testenv/fuzzCommandStack.inputs/<name> \
  build/asan/fuzz/crash-<hash>
```

### valgrind

After the GCC build:

```sh
ctest --test-dir build/gcc -C valgrind -L valgrind --output-on-failure
```

Each test of `ed_add_test` has a second test, `<name>.valgrind`, with the label `valgrind`. `-C valgrind` is necessary: without it, `ctest` does not run these. A memory error or a "definitely lost" block fails the test; `tools/valgrind.supp` lists the blocks of libraries that valgrind ignores. A "possibly lost" block does not: `ctest -V` prints it, and `tools/check.sh` prints it when the tests pass. The app has hundreds of them, from libraries, so `testApp.start.valgrind` does not print them, and `tools/check.sh` prints nothing for it. Only the summary of valgrind has their count: see `ctest -V`, or `build/gcc/Testing/Temporary/LastTest.log`.

## Exported symbols

Symbols are hidden by default, also those of ImGui. To use a class or a function of `usdeed_base` from another library, mark it with `ED_BASE_API` (`usdeed/base/api.h`):

- A class that another library derives from, or that a `dynamic_cast` crosses: mark the class (`class ED_BASE_API PanelBase`). All the libraries must use one type information.
- Else mark each public function that is not inline (`ED_BASE_API void Redo();`).

`usdeedCore` is a module that nobody links. It has no export macro: add one only if a symbol must be exported.

The `symbols.txt` of each library folder lists the symbols that the library exports, and the tests `testSymbols_*` compare it with the library. Only the `gcc` preset runs them: the compilers do not export the same weak symbols. The linker script `usdeed/exports.map` lets a library export only symbols of the namespace `ed`: the headers of libstdc++ export `std` anyway.

After an intended change, run `ctest --test-dir build/gcc -R testSymbols --output-on-failure`: each failed test prints the difference, and the command that updates its list. Check that each new line has a purpose.

## Formatting

Format C++ with `clang-format` (LLVM style, see `.clang-format`). Indent with two spaces (see `.editorconfig`).

## Code rules

- Follow the C++ Core Guidelines and write modern C++.
- Do not add a name that starts with an underscore and an uppercase letter, for example `_GetContext`: C++ reserves these names for the compiler.
- Mark each class or struct that is not made to be a base class as `final`.
- Mark a function `[[nodiscard]]` when it is a mistake to ignore its result, also a non-`const` one such as `GetInstance()`, and put it on each override. Do not mark a function that is also called for its effect, and whose result is optional. clang-tidy does not find all of them.
- Use an `enum class` instead of a `bool` for a function parameter: `Apply(Direction::Undo)`, not `Apply(false)`.
- A `.h` file is public API. Prefer a `.cpp` file without a header for an implementation, unless a header is necessary. See the panels in `usdeed/core/panel`.
- The code runs only on Linux for now. Add nothing that blocks Windows and macOS.
- Use C++20, but no library feature that GCC 11 does not have, for example `std::format`. OpenUSD tests with GCC 11.5. GCC 11 is not on `ws`, the workstation of the maintainer, so no check finds this.
- The project uses semantic versioning. The versions follow from the semantic commit titles on `main` (see "Pull request titles" in `.claude/skills/do/SKILL.md`). Do not automate versions, tags, or releases yet: that comes before the first release.

## Architecture

All project code is in the `ed` namespace. Use the macros in `usdeed/ed.h` (`ED_NAMESPACE_OPEN_SCOPE`, `ED_NS`, `ED_DISABLE_COPY_AND_ASSIGN`).

The plugin system uses only OpenUSD `Plug` and `TfType`. Each extension type is a `TfType` with a factory. A `REGISTER_*` macro defines the type in a `TF_REGISTRY_FUNCTION`. The plugin `plugInfo.json` declares the same type, so `Plug` can load the library the first time that the type is needed.

Libraries:

- `usdeed/base`: shared library `usdeed_base`. It holds the extension points and their registries. It links only `tf`, `plug`, and `vt` (the values of the parameters).
- `usdeed/core`: plugin module `usdeedCore.so`. It holds the default systems, panels, actions, and context states, and the record of the edits for undo. It links ImGui, Hydra, and `usdImaging`.
- `usdeed/bin`: the `usdeed` executable. It registers the plugins and runs the systems.
- `usdeed/scratch`: experiments. They are not in the build.

Extension points in `usdeed/base`:

| Concept | Base class | Registration | Purpose |
|---|---|---|---|
| System | `System` | `TF_REGISTRY_FUNCTION(ED_NS::SystemRegistry)` | Runs once per main loop iteration, for example the UI loop. |
| Panel | `PanelBase` | `REGISTER_PANEL` | Draws one ImGui window. |
| Action | `ActionBase` | `REGISTER_ACTION` | What the user starts. It holds its parameters, edits the stage, and returns an `ActionResult`. |
| Command | `CommandBase` | None: the code that pushes a command makes it | One entry of the undo stack, with `Redo()` and `Undo()`. |
| Context state | `ContextStateBase` | `REGISTER_CONTEXT_STATE` | Typed data in a `Context`, made on first access. |

A `Context` holds the editor state (stage, selection, UI, actions and their undo stack). `ContextManager` holds the current context and swaps it for the next one between iterations. `CommandStack` holds the undo and redo history.

An action holds its parameters, and `Execute()` says what comes next: `Done`, `Adjustable`, `NeedsInput`, `Failed`, or `Cancelled`. `ActionState` (`usdeed/core/context/action.h`) runs the actions, records their edits, and holds the active action: the one that the user can still change. The panel `DialogPanel` shows it: after `Adjustable`, each change executes it again, in place, and after `NeedsInput`, only its "Run" button. All the `Execute()` of the active action are one undo entry.

An action has no code for undo. `ActionState` (`usdeed/core/context/action.h`) runs it, and holds the `CommandStack`. Outside, the stack is `const`: only `ActionState` pushes, undoes, and redoes. The commands that it gives are not `const`: do not call their `Undo()` or `Redo()`. Each run has a new action object, and a `LayerTracker` (`usdeed/core/undo/tracker.h`) records the edits of the layers during `Execute`. A run that succeeds pushes one command, which holds the old and new values; a run that fails or is cancelled is rolled back. The caller makes the object with `ActionRegistry::CreateAction`, sets some parameters by name, and gives it to `ActionState::Run`. An action that runs another one does the same, and both are one entry. The `Undo` and `Redo` actions call `ActionState::Undo` and `Redo`, which an action can also call, but only before its first edit.

The values of an action are only in its parameters (`usdeed/base/action/parameter.h`), which it adds in its constructor. `Parameter::Set` refuses a wrong type, a value outside the hard limits, and a NaN. An empty value means "not set": `Execute` sets it, for example with a random draw, and a later `Execute` of the object keeps it. The type of a value must be registered with `TfType`, also an enum. Each action has a `static bool CanExecute(Context &)`, which `ActionRegistry::CanExecute` calls through the factory, without an object of the action. A missing or wrong one is a compile error.
