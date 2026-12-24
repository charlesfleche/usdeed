# Plan: initial tooling

Feature: #2

## Goal

An agent cannot push code to a pull request before all the static and runtime checks pass on the workstation `ws`. A local branch can be broken.

The maintainer approved this plan on 2026-12-22, after four rounds of questions in the comments of #2.

## Design decisions

### Build

- **C++20.** It is the highest standard that is not experimental in the compilers that OpenUSD tests: GCC 11.5, Visual Studio 2022, and Apple Clang 16. A loop with an index replaces `std::views::enumerate`, which is C++23. `TfStringPrintf` replaces `std::format`, which the library of GCC 11 does not have. The concepts, such as `std::derived_from`, stay.
  - Rejected: C++17, which OpenUSD uses: C++20 is supported everywhere that OpenUSD is. C++23: it is experimental in these compilers, and Clang cannot build the OpenUSD headers with it (a `std::unique_ptr` of the incomplete type `UsdPrimDefinition`).
- **GCC and Clang both build everything.** Two compilers find more problems, clang-tidy and libFuzzer need Clang, and it prepares macOS. Each compiler has its own list of warnings, because Clang does not know some GCC options. All warnings are errors.
- **CMake presets** give the configurations: `gcc`, `clang` (with coverage), and `asan` (Clang, with ASan and UBSan).
- **Symbols are hidden by default**, with an export macro for each library, as OpenUSD does with `ARCH_EXPORT`. This also works on Windows. A file lists the permitted symbols of each library, and a test compares it with the real list: a new symbol is then visible in the review.
- **The GTK title bar is off**, with `glfwInitHint(GLFW_WAYLAND_LIBDECOR, GLFW_WAYLAND_DISABLE_LIBDECOR)`. GLFW then does not load `libdecor`, GTK, and `librsvg`. The start is about 0.1 s faster, and valgrind has fewer reports. The compositor draws the title bar. On a compositor that refuses, such as GNOME, GLFW draws a plain border without a title or buttons.
  - Rejected: only an environment variable in the tests, because the tests must run the same code as the app. No title bar at all (`GLFW_DECORATED`): it saves nothing more.

### Static checks

- **Format**: the current LLVM style with 2 spaces.
  - Rejected: a style close to OpenUSD. It changes almost half of the lines, and the maintainer wants the smallest diff.
- **clang-tidy** on the files that the change affects only, because it is slow: most of the time goes to the OpenUSD headers. Whole families of checks are on, and all findings are errors.
  - Only two things are disabled at the start: `modernize-use-trailing-return-type`, which is a matter of taste and changes almost each function, and the `cert-*` names that only repeat another check.
  - Disable another check only when this project needs it, and write the reason next to it.
  - Rejected: the list of disabled checks of the `lpd8editor` repository.
- **cppcheck**. All findings are errors.
- **More warnings**, such as `-Wconversion` and `-Wold-style-cast`.

### Tests

- **Framework**: CTest, and one plain executable for each test, with `TF_AXIOM`, as OpenUSD. The tests are in a `testenv` folder next to the code of each library. The layout of the repository does not change.
  - Rejected: GoogleTest and Catch2. OpenUSD does not use them, and they are a new dependency.
- **ASan with UBSan** on all the tests, with the default fast stacks and a short ignore list for OpenUSD and fontconfig. The list names the exact functions where possible: a line hides each leak that has this name anywhere in its stack, and OpenUSD calls our code when it loads a plugin.
  - Rejected: `fast_unwind_on_malloc=0` by default. It is some times slower, and finds the same leaks. Use it by hand when a stack is too short to understand.
- **valgrind** on the library tests, and on one test that starts the app and draws some frames. The other UI tests do not run in valgrind: the start of the app takes about 30 s there. Only memory errors and "definitely lost" blocks stop a push. "Possibly lost" blocks are only printed.
- **Fuzzing**: libFuzzer compares `CommandStack` with a simple model, after each step. The hook runs the saved inputs, and 30 s of new ones. Each input that fails becomes a saved input. The rules are in "CommandStack".
- **Offscreen**: a script starts the normal app in a private headless `sway`, with software OpenGL, and saves an image with `grim`. Nothing opens on the desktop of the maintainer, and the app has no new code for it.
  - Rejected for now: an EGL mode in the app. It is new code, and the GLFW code is then not tested. The null platform of GLFW does not work on `ws`.
- **UI tests**: Dear ImGui Test Engine simulates clicks and keys. It is compiled into `usdeedCore` only in a test build. Its tests run as one more `System`, so `ui.cpp` needs no `#ifdef`. This part is not tested yet. Its license is free for open source projects, but it is not an OSI license, so the normal build must not download, compile, or link it.
  - The tests check the state (the stage, the selection, the command stack), not the pixels. One test checks that the image is not empty.
  - Rejected: our own events in `ImGuiIO`, because each test then needs pixel positions. Reference images: a new version of a font, Mesa, or ImGui changes them.
- **Coverage**: 100% of the lines of `usdeed/base`, `usdeed/core`, and `usdeed/bin`, measured with `llvm-cov`. All the code counts, not only the changed lines. Branches do not count. The tests, `extern`, and `scratch` do not count.
  - `llvm-cov` cannot ignore marked lines. A line that no test can run is removed or changed. If that is not possible, `/do` asks the maintainer.
  - Until the Task that reaches 100%, the check only prints the number. Else, no earlier Task could be pushed.
  - Rejected: `gcovr`, which can ignore lines. The maintainer prefers the LLVM tools.
- **Clean exit**: `RunSystems` destroys the systems before it returns. Today, the destructor of `UISystem` never runs. The coverage needs it, and the leak reports get shorter.

### CommandStack

The stack must be very solid. The fuzzer checks these rules:

1. Undo, then redo, gives the same state.
2. A push removes the commands that were undone.
3. An obsolete command is never in the stack after the operation that made it obsolete.
4. `CanUndo` and `CanRedo` always agree with the position in the stack.

When a command becomes obsolete during an undo or a redo, the stack removes it and all the commands after it. This behavior stays: the later commands can depend on the one that is gone.

### Push

- `tools/check.sh` runs all the checks, and the independent ones in parallel. The maintainer can start it by hand. The hook `tools/githooks/pre-push` calls it.
- `git config core.hooksPath tools/githooks` turns the hook on, once for each clone.
- The hook runs on each push, also of the maintainer, except when the push changes only documentation or `.claude`.
- It refuses a worktree with changes that are not committed: it would test other code than the pushed code.
- When all the checks pass, the script writes the tested commit in the build folder. The hook does not test that commit again.
- `/do` may use `git push --no-verify` only after 3 failed attempts to fix the checks. It then writes a comment with the check that fails, its output, and what it tried, and sets the label `question`. The pull request is or becomes a draft, so `run.py` cannot merge it.
- Rejected for now: GitHub Actions. It needs a ready OpenUSD build.

### GitHub

- `run.py` checks the semantic title just before it merges a pull request into `main`. If the title is wrong, it does not merge, and writes the reason. Commits inside a branch are not checked, because the squash removes them. A check in the CI comes with the CI.
- `/do` adds a screenshot before and one after, when the diff changes the UI, with `gh pr comment --attach`. The images are public, as the repository is.
  - Rejected: base64, which GitHub removes. A `screenshots` branch, which is not necessary with `--attach`.

### Rules for the code

They go in `CLAUDE.md`:

- Follow the C++ Core Guidelines and modern C++.
- A `.h` file is public API. Prefer a `.cpp` file without a header.
- Linux only for now, but nothing that blocks Windows and macOS.
- No library feature that GCC 11 does not have. GCC 11 is not on `ws`, so no check finds this.
- Semantic versioning and semantic commit titles, without automation of versions, tags, or releases.

## Tasks

In the order of implementation. Each one is one pull request.

| | Task | Content | After |
|---|---|---|---|
| 1 | Build in C++20 with GCC and Clang | The presets, the warnings as errors, and the small port | - |
| 2 | Add `tools/check.sh` and the pre-push hook | The two builds and the format check, the new push rules of `/do`, and the README | 1 |
| 3 | Write the code rules in `CLAUDE.md` | The rules above | - |
| 4 | Check the semantic title before a merge | `run.py` | - |
| 5 | Add clang-tidy and cppcheck, and fix `base` and `bin` | The configuration, and the findings in these two folders | 2 |
| 6 | Fix the clang-tidy and cppcheck findings in `core` | The check then applies to all the code | 5 |
| 7 | Add CTest and the tests of `base` | `CommandStack`, the registries, and the contexts | 2 |
| 8 | Export only the necessary symbols | The macros, the lists, and their test | 7 |
| 9 | Run the tests with ASan, UBSan, and valgrind | The `asan` preset and the ignore lists | 7 |
| 10 | Fuzz `CommandStack` | The fuzzer, the model, and the saved inputs | 9 |
| 11 | Run the app offscreen | The `sway` script, a first test of the app, no `libdecor`, and the clean exit | 9 |
| 12 | Add screenshots to the pull requests | The new rule in `/do` | 11 |
| 13 | Add the UI tests | Dear ImGui Test Engine, with clicks and keys in the panels | 11 |
| 14 | Require a coverage of 100% | The missing tests, then the check stops a push | 6, 8, 10, 13 |

Each Task that adds a check adds it to `tools/check.sh`.

One more Task is in the backlog, outside this Feature: enable `modernize-use-trailing-return-type` and fix its findings.

## Facts

Tested on `ws`, on `main` at 3e220a4, with OpenUSD 26.11.1, GCC 14, and Clang 19.

- A full Debug build takes about 23 s.
- In C++20, both compilers build everything after the change of `undo.cpp`.
- Clang finds 7 places where a type is declared as `struct` in one file and as `class` in another (`Context`, `System`). This can break the link on Windows.
- For `hydra.cpp`, clang-tidy takes 15 s with one cheap check, and more than 100 s with all the families. The first run on 18 files gave about 370 findings, and `misc-include-cleaner` gives 136 of them.
- `libusdeed_base.so` exports 1073 symbols, and `usdeedCore.so` exports 6189. ImGui is 1645 of these.
- ASan reports leaks from OpenUSD and fontconfig only. UBSan found nothing. A first test of `CommandStack` is clean in valgrind.
- Software OpenGL needs `MESA_GL_VERSION_OVERRIDE=4.6COMPAT` and `MESA_GLSL_VERSION_OVERRIDE=460`, because the app asks for GLSL 4.60.
- The app writes its coverage only if it exits normally. In `sway`, `swaymsg '[title="usdeed"] kill'` closes the window normally.
- One start of the app covers 69% of the lines: 190 of 614 are missing. A run without a display and a run without EGL cover the two failures at the start.
- `llvm-cov` needs one `-object` for each library. The LLVM tools have the suffix `-19` on `ws`.
- ImGui reads and writes `imgui.ini` in the current folder. Each UI test must start in an empty folder.
- `/do` runs from the session clone, on `main`. The new rules of `/do` (Tasks 2 and 12) thus apply only after this Feature is merged. The hook applies earlier, to each branch that contains it, in a clone where it is turned on.
