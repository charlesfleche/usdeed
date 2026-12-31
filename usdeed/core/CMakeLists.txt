# The sources that the module and its tests share. usdeedCore exports nothing,
# so its tests cannot link to it: they link these objects.
add_library(usdeedCoreObjects
  OBJECT

  action/activate.cpp
  action/activate.h
  action/cylinder.cpp
  action/select.cpp
  action/select.h
  action/sphere.cpp
  action/sphere.h
  action/stage.cpp
  action/stage.h
  action/tool.cpp
  action/tool.h
  action/transform.cpp
  action/transform.h
  action/types.cpp
  action/types.h
  action/undo.cpp

  context/action.cpp
  context/action.h
  context/selection.cpp
  context/selection.h
  context/stage.cpp
  context/stage.h
  context/tool.cpp
  context/tool.h
  context/ui.cpp
  context/ui.h
  context/viewport.cpp
  context/viewport.h

  panel/numbers.cpp
  panel/numbers.h

  tool/angles.cpp
  tool/angles.h
  tool/gizmo.cpp
  tool/gizmo.h
  tool/measurement.cpp
  tool/measurement.h

  undo/diff.cpp
  undo/diff.h
  undo/recorder.cpp
  undo/recorder.h
  undo/tracker.cpp
  undo/tracker.h
)

target_include_directories(usdeedCoreObjects
  SYSTEM
  PUBLIC
    ${PXR_INCLUDE_DIRS}
)

target_link_libraries(usdeedCoreObjects
PUBLIC
  usdeed_base
  sdf
  usd
  usdGeom
  hd
# No source here uses ImGui. clang-tidy checks each header with the compile
# command of the first file of usdeed/core, one of these: it needs all the
# include folders.
PRIVATE
  ImGui
)

add_library(usdeedCore
  MODULE

  panel/action.cpp
  panel/button.h
  panel/demo.cpp
  panel/diagnostic.cpp
  panel/dialog.cpp
  panel/hierarchy.cpp
  panel/hydra.cpp
  panel/layout.h
  panel/overlay.cpp
  panel/overlay.h
  panel/plugin.cpp
  panel/select.cpp
  panel/select.h
  panel/tool.cpp
  panel/undo.cpp

  system/ui.cpp
  system/ui.h

  tool/measure.cpp
  tool/transform.cpp

  plugInfo.json
)

if (ED_UI_TESTS)
  target_sources(usdeedCore PRIVATE testenv/uiTests.cpp)
endif ()

# Copy plugInfo.json next to usdeedCore.so: its LibraryPath is relative.
file(GENERATE
  OUTPUT $<TARGET_FILE_DIR:usdeedCore>/plugInfo.json
  INPUT ${CMAKE_CURRENT_SOURCE_DIR}/plugInfo.json
)

set_target_properties(usdeedCore
PROPERTIES
  PREFIX ""
)

target_include_directories(usdeedCore
  SYSTEM
  PRIVATE
    ${PXR_INCLUDE_DIRS}
)

target_link_libraries(usdeedCore
PRIVATE
  usdeedCoreObjects
  usdeed_base
  ImGui
  hd
  hdx
  usdImaging
  usdImagingGL
)

ed_check_exports(usdeedCore)

# Loads usdeedCore as the app does, without a display.
ed_add_test(testPlugin usdeed_base)
add_dependencies(testPlugin usdeedCore)
target_compile_definitions(testPlugin
  PRIVATE
    ED_CORE_PLUGINFO="$<TARGET_FILE_DIR:usdeedCore>/plugInfo.json"
)

# The states of usdeed/core/context.
ed_add_test(testContextStates usdeedCoreObjects)

# The diff of a layer.
ed_add_test(testRecorder usdeedCoreObjects)

# The layers of a stage.
ed_add_test(testTracker usdeedCoreObjects)

# The runs of the actions.
ed_add_test(testRun usdeedCoreObjects)

# The active tool, and the action that sets it.
ed_add_test(testTool usdeedCoreObjects)

# The action Transform.
ed_add_test(testTransform usdeedCoreObjects)

# What a tool gets from the viewport.
ed_add_test(testViewport usdeedCoreObjects)

# What the Measure tool computes.
ed_add_test(testMeasure usdeedCoreObjects)

# What the gizmo of the Transform tool computes.
ed_add_test(testGizmo usdeedCoreObjects)

# A plugin that testRun and testTool load, in a folder of its own for its plugInfo.json.
add_library(testLazyPlugin MODULE testenv/lazyPlugin.cpp)
set_target_properties(testLazyPlugin
  PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/lazyPlugin
)
target_include_directories(testLazyPlugin SYSTEM PRIVATE ${PXR_INCLUDE_DIRS})
target_link_libraries(testLazyPlugin PRIVATE usdeed_base)
file(GENERATE
  OUTPUT $<TARGET_FILE_DIR:testLazyPlugin>/plugInfo.json
  INPUT ${CMAKE_CURRENT_SOURCE_DIR}/testenv/lazyPlugInfo.json
)
foreach (test testRun testTool)
  add_dependencies(${test} testLazyPlugin)
  target_compile_definitions(${test}
    PRIVATE
      ED_LAZY_PLUGINFO="$<TARGET_FILE_DIR:testLazyPlugin>/plugInfo.json"
  )
endforeach ()
