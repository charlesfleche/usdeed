# Plan: interactive viewport tools, Measure and Transform

Feature: #274

## Goal

The user works directly in the 3D viewport with a tool. One tool is active at a time, or none.

- **Measure**: draw a line between two points. A panel shows the points, the distance, and the angles.
- **Transform**: move, rotate, and scale the selected prims with a gizmo, as the Transform tool of Blender does. Each drag is one undo entry.

Hydra draws the lines and the gizmo. They are never prims of the stage.

This is a prototype. The maintainer approved this plan on 2026-12-31, after an interactive session.

## The Hydra words used here

The maintainer is new to Hydra, and reviews all the code. Explain each Hydra concept at its first use, in the comments of the code, the commits, and the pull request: what it is, and why we need it. If a comparison with USD or OpenGL helps, give it.

- **Hydra** is the part of OpenUSD that turns a scene into an image.
- A **scene index** is the list of things to draw that Hydra reads: a tree of prims, as a USD stage has, but only in memory. OpenUSD makes one from the stage. We can write our own, with prims that are in no stage.
- A **data source** is a value of a prim in a scene index, for example its points or its matrix. It has the role of an attribute in USD.
- A **renderer** makes the pixels. Storm uses the GPU, Embree uses the CPU.
- An **engine** (`UsdImagingGLEngine`) ties these together: it reads a scene index, and asks one renderer for an image.
- A **pick** asks Hydra which prim is under some pixels. It is a small render that writes the numbers of the prims in place of colors.

## Concepts

| Concept | Role | Library |
|---|---|---|
| `ToolBase` | A tool. It receives a `Context` once in each frame while it is active | `usdeed_base` |
| Tool registry, `REGISTER_TOOL` | Finds the tools by their `TfType`, as for the panels and the actions | `usdeed_base` |
| `ToolState` | The active tool of a context | `usdeedCore` |
| Viewport state | What a tool needs from the viewport: the camera, the mouse, the pick of the scene, and the prims to draw | `usdeedCore` |
| Set Active Tool | The action that starts and stops a tool | `usdeedCore` |
| Transform | The undoable action that edits the prims. The Transform tool runs it | `usdeedCore` |

## Design decisions

### Tools

- **`ToolBase` knows no Hydra and no ImGui.** It is like `PanelBase`: the base library has the extension point, and the tools of `usdeedCore` call Hydra and ImGui directly.
  - Rejected: simple shapes in `usdeed_base`, which the viewport turns into Hydra prims. It is one more layer, and the panels do not work like this.
- **One active tool.** Blender, Maya, Houdini, and 3ds Max also have one. There is none by default. The context holds it, so New Stage resets it.
- **One action, "Set Active Tool"**, with the name of the `TfType` of the tool as its parameter. An empty name means no tool. It edits no layer, so it has no undo entry without more code.
  - Rejected: one action to activate and one to deactivate, for each tool.
- **The code of a tool loads at its first activation.** The list of the tools comes from `Plug`, which does not load a plugin.
- **A "Tools" panel** lists all the tools, and shows which one is active. A click on the active one turns it off.
- **Each tool draws its own panel**, all the time that it is active.
- **The active tool gets the mouse of the viewport first.** What it does not use goes to the selection, as today. With Transform, a click outside of the handles selects. With Measure, a click never selects. ImGui comes before both: a click in a panel is not for the viewport.

### Drawing over the scene

- **A second engine draws the tool prims over the finished image.** It always uses Storm. So a gizmo is always visible, and looks the same with any renderer of the scene. Blender also draws its gizmos in a separate pass, without a depth test against the scene.
  - Rejected: the gizmo in the engine of the scene, moved close to the camera. In a test with Embree, the view was empty and the app crashed. The cause was not studied.
  - Rejected: `displayInOverlay`, a property of Hydra prims. `UsdImagingGLEngine` has no render task for it, so it draws nothing.
- **The first draw of a tool makes the engine.** The start of the app does not pay for it.
- **It renders only a rectangle around the tool prims.** For the gizmo: 271 x 271 pixels, not 1280 x 720.
- **If the data of a tool prim is the same, do not change the prim.** To make all of them again at each frame costs three times more than to draw them. To move the gizmo, change only its matrix.

### Measure

- Press, drag, release. The line stays after the release, until another line starts or the tool is turned off.
- No undo entry: nothing is edited.
- **The point under the mouse** is on the surface that the pick of the scene finds. Over empty space, it is on a plane that faces the camera: through the origin of the world for the first point, and through the first point for the second.
- **The panel** shows the first point, the second point, the distance, and the rotation. It keeps the values as long as the line.
- **The rotation** is the shortest one from the +X axis of the world to the line: the angles around X, Y, and Z in degrees and in radians, and the quaternion. A line has no roll, so it needs a reference. With +X, a line on the ground of a Y-up stage has only a Y angle.
- **Meters, but not by default.** If the stage sets `metersPerUnit`, the panel converts the distance. If not, it shows scene units, without "m". OpenUSD assumes centimeters there: check `UsdGeomStageHasAuthoredMetersPerUnit()`.

### Transform

- **USD changes during the drag.** The Transform action is the active action of `ActionState`: each move of the mouse sets its parameters and executes it again, which keeps one undo entry. The release of the mouse releases the action. `PLAN-0115` prepared this.
  - Rejected: move the prims only in Hydra, and edit USD at the end. The panels then show old values, and with OpenExec a change of USD can change other values too.
- **The bake.** If the transform ops of a prim are not those of `UsdGeomXformCommonAPI`, the first real move replaces them, in the same undo entry. A press alone edits nothing. A prim that is already compatible keeps its ops.
  - The bake keeps `resetXformStack`.
  - The API cannot hold a shear: it is lost, with a warning.
  - **An animated transform refuses the drag**, with a message in the panel, and nothing changes. The viewport shows only the default time, and a bake loses the animation.
- **The axes.** With one prim, those of the prim. With several, the axes of the world to move and to rotate, and the axes of each prim to scale. The API scales only on the axes of the prim: a scale of a rotated prim on the axes of the world is a shear.
- **The center.** With one prim, its pivot. With several, the average of their pivots: they rotate around it together. Each prim scales around its own pivot.
- **A scale stops at a small positive value**: after a scale of zero, no later scale brings the shape back.
- **Which prims.** If a parent and its child are selected, only the parent is edited. Prims that are missing, inactive, in an instance, or not Xformable are ignored. Without a prim to edit, there is no gizmo.
- **The gizmo** looks roughly like the one of Blender. All its sizes are in units of 75 pixels, and do not change with the distance:

  | Handle | Shape | Size | Effect |
  |---|---|---|---|
  | Move X, Y, Z | Cone | From 1.415 to 1.665, radius 0.06 | Moves on the axis |
  | Move, center | White circle | Radius 0.2 | Moves in the plane of the screen |
  | Rotate X, Y, Z | Half circle, the half in front | Radius 1, 3 pixels wide | Rotates around the axis |
  | Rotate, outer | White circle | Radius 1.2 | Rotates around the view direction |
  | Scale X, Y, Z | Line with a box | From 0.2 to 0.775, box of 0.1 | Scales on the axis |

  The lines are 2 pixels wide. The colors are `#ff3352` (X), `#8bdc00` (Y), and `#2890ff` (Z). The handle under the mouse is lighter.
- **The handle under the mouse.** Compare two ways: the distance on the screen between the mouse and each handle, or a pick in the engine of the tools, which does not contain the scene. Without a clear winner, take the distance: a test needs no window for it. Blender draws only the gizmos again in a small area around the mouse, first within 3 pixels, then within 10.
- **The panel** shows the translation, the rotation, and the scale of one prim, or the change of the current drag for several prims. It is read-only.
- **The generic panel of the parameters stays hidden during a drag.** The action is `Adjustable`, so its panel opens without this rule.
- **No cancel of a drag.** Escape closes the app, and `ActionState` cannot remove the entry of the active action. The user releases the mouse, then undoes.

## Out of scope

- Cancel of a drag, snapping, handles to move on a plane or to scale on all the axes, and typed values.
- Camera navigation, animation, and keyboard shortcuts.
- Several active tools.
- The selection out of the stage (#241). It comes after this Feature.

## Tasks

In the order of implementation.

| | Task | Content | After |
|---|---|---|---|
| 1 | #276 Add the tools, the Set Active Tool action, and the Tools panel | `ToolBase`, its registry, and `ToolState` | - |
| 2 | #277 Draw tool prims over the scene, and give the mouse to the active tool | The second engine, and the viewport state | 1 |
| 3 | #278 Add the Measure tool | The line and its panel | 2 |
| 4 | #279 Add the Transform action | The bake, move, rotate, scale, and undo, without a window | - |
| 5 | #280 Add the Transform tool, with its move handles | The gizmo, the hover, the drag, and the panel | 2, 4 |
| 6 | #281 Add the rotate handles to the Transform tool | Three half rings, and the outer ring | 5 |
| 7 | #282 Add the scale handles to the Transform tool | Three lines with a box | 5 |

## Facts

Tested on 2026-12-31 with a temporary program, with OpenUSD 26.11.1, on an AMD RX 480, in a window of 1280 x 720 with one sphere.

- **Our own prims in Hydra.** `HdSceneIndexPluginRegistry::RegisterSceneIndexForRenderer` takes a callback, which each engine calls when it makes its renderer. The callback gets the scene index of the engine, and returns the one to use in its place: a `HdMergingSceneIndex` of the first one and of our `HdRetainedSceneIndex`. Register it first, then make the engine. It is called for all the engines of the process: return the input unchanged for the engine of the scene.
- **The second engine** renders an empty stage in memory. Its clear color has an alpha of 0, and the present task of Hydra blends its image over the window. Clear the depth of the rectangle before it (`glScissor`, then `glClear`), or the depth of the scene hides the gizmo.
- **The rectangle.** `SetRenderViewport` with a position that is not zero makes buffers of the size of the rectangle, and draws them at this position. The projection matrix must then be cropped to the rectangle. The result differed from a full render by 1 pixel.
- **The colors** go to the screen as they are, without a conversion to linear.
- **Times**, with `glFinish` after each pass:

  | Pass | Time |
  |---|---|
  | The scene | 0.7 ms |
  | The gizmo, full window or rectangle | 0.6 ms |
  | The gizmo in the rectangle, with all its prims made again at each frame | 1.9 ms |
  | A pick in the engine of the tools, after the first one | 1.3 ms |

  The first pick is slower, because it compiles shaders: 20 ms on this GPU, and about 1 s with software OpenGL.
- **The path of a pick** is empty for our prims unless they have the data source `primOrigin`, with their `scenePath`.
- **The edges have no antialiasing**, in the scene and in the gizmo. `HDX_MSAA_SAMPLE_COUNT` at 1, 4, and 8 gave the same number of colors. The cause was not found.
- `UsdGeomXformCommonAPI::GetXformVectors` also works for ops that are not compatible: it splits the matrix into its components, and drops the shear without a warning. The bake must look for the shear itself.
