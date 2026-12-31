# usdeed

The requirements and the main concepts are in [`docs/architecture.md`](docs/architecture.md). The decisions are in [`docs/adr/`](docs/adr/README.md).

## Notes

```sh
sudo apt install libxrandr-dev libxinerama-dev libxcursor-dev libxinput-dev libxi-dev
```

Build against the most recent OpenUSD install in `~/opt`, from the root of the repository:

```sh
ls -d ~/opt/OpenUSD-v*/ | sort -V | tail -1
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DUSD_ROOT=<most recent OpenUSD install>
cmake --build build -j$(nproc)
```

### Plugins

- TF_REGISTRY_FUNCTION: to register a type registration https://openusd.org/release/api/registry_manager_8h.html#ab1604c7efa4277ed6ee17fddaf70075f
- Plugin registry usage: https://openusd.org/release/api/class_plug_registry.html#ada54bcdd334de360eddab430894dd5ac
- TfType::Define https://openusd.org/release/api/class_tf_type.html#a90f25d1b0e574a1a0e92e50c487813f9

### NOW

## Q&A

* How do I guarantee that a mutable Command runs in the main thread only ?
* 
* Undo scope

```python
# In your Python API
with my_editor.UndoScope("Bulk Edit"):
    # Anything that happens inside here is caught by your 
    # C++ TfNotice buffer, grouped, and pushed as one Command.
    prim.GetAttribute("radius").Set(10)
    prim.GetAttribute("width").Set(20)
```

## TODO

* Exploratory project
   * Undo / Redo
     * Split Action / Command
     * Create many cylinders action
     * Undo / Redo the action
     * Activate Action
     * New Stage Action
     * Select Action
     * protected setObsolete()
   * Remove selection stuff from StageState
   * Hydra USD + Hydra custom widget + imgui
     * Select from viewport
     * C++ Undoable Modal Command: Move Xformable with 3D Widget
       * Drag quad sets Suzanne Zup
       * See UsdImagingSelectionSceneIndex
       * Position update needs to happen at the Hydra level, not USD
         * USD commit at the end of the drag
       * Simple quad
         * HdRenderIndex::InsertSceneIndex
         * UsdImagingStageSceneIndex
         * UsdImagingCreateSceneIndices()
   * Multiple contexts
   * An undoable command that modify all contextes (reset all objects to origin) while dragging / moving an object
   * Split core UI stuff into baseUi (just the system) / coreUi (the panel)
     * This is to check if plugin registration and ImGui context sharing works well
   * Network operation: synchronize layers between two apps
   * Python command: Create Cube + Menu Entry
   * Render another AOV
   * Other Hydra renderer
   * ImGui docked
   * Not continuous render
   * Async work progress bar
   * Keyboard shortcut

* Editing features
   * Show GeomSubsets
   * Asset creator like we've been shown at an internal meeting to conform to the usd asset wg specs
   * Outliner inspector
   * Log viewer (filter by debug, info, error, etc)
   * See Geom / Skel bind transform
   * Transform Xformable
   * Set variants
   * UV editor
   * Show vertex colors
   * Show primvars / interpolation
   * Create Prim by IsA Schema
   * Graph editor
   * Transform bones
   * Animation timeline
   * Animation playback
   * Spreadsheet viewer a la Houdini
   * Python script window ? Or RPC from another editor ?
   * Attributes inspector
   * Attribute values inspector
   * Metadata inspector
   * Layer stack inspector
   * Composition inspector
   * Animation curve inspector
   * extent / extentHints viewer
   * render to images
   * render to video with ffmpeg
   * integration with USD validation framework
   * Render AOVs inspector / viewer
   * Send rendered images to external viewer

* Features to explore the architecture
   * Modal operations: 3D Transform widget
   * Multithreading: Asset explorer / DnD based on thumbnails metadata
   * Networking: implement colaboration protocol like Omniverse
   * Drag and Drop: drop prim into current Stage

* Constraints
   * No python required
   * Plugin system purely based on USD Plug
   * Simple UI framework like imGui
   * Core dependencies vendored or from USD distribution
   * Linux / macOS / Windows
   * No login / third party accounts required to
     * Get the source code
     * Develop on the source code
     * Build the source code
     * Run the application
   * Time to first pixel < Kitware F3D

* Distribution
   * Three versions OS
      * Tiny, bring your own USD
      * Core, usdeed + USD build
      * Universe, usdeed + USD build + all Open Source USD libraries, aka "The best entry point to discover USD"
   * base should be a plugin itself

* Example tools
  * Asset budget / validation tool
  * Build assets from very large DB
    * SuperMat
    * TexVerse
    * Objaverse
  * Model inspector
     * Open a scene (like Moana) unloaded
     * Display a filterable flat list of all Models / Assembly / GPrim
     * Selecting one or several elements in the list will display
        * Selecting 9 elements will display them in a 3x3 grid

* Perfs
  * Support [Tracy Profiler](https://github.com/wolfpld/tracy)

* UI/UX
  * Undo
    * CommandRegistry::GetInstance().CanExecute(commandTfType, context) to grey out commands in UI


## Checks

Run all the checks (GCC build, Clang build, format):

```sh
tools/check.sh
```

Turn on the `pre-push` hook once for each clone. It then runs the checks before each push:

```sh
git config core.hooksPath tools/githooks
```

**Warning:** with this setting, a branch brings its own hooks, and git runs them on a checkout. Never check out the branch of a stranger in this clone or its worktrees. Read it on GitHub, or in a clone without the setting.

Only `/do` may skip the hook with `git push --no-verify`, after 3 failed attempts to fix the checks.

## Dependencies

- cmake
- clang
- clang-format
