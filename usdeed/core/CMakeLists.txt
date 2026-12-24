add_library(usdeedCore
  MODULE

  action/cylinder.cpp

  context/command.cpp
  context/command.h
  context/selection.cpp
  context/selection.h
  context/stage.cpp
  context/stage.h
  context/ui.cpp
  context/ui.h

  panel/action.cpp
  panel/command.cpp
  panel/diagnostic.cpp
  panel/hierarchy.cpp
  panel/hydra.cpp
  panel/plugin.cpp
  panel/undo.cpp

  system/ui.cpp
  system/ui.h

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
    ${IMGUI_SOURCE_DIR}
    ${PXR_INCLUDE_DIRS}
)

target_link_libraries(usdeedCore
PRIVATE
  usdeed_base
  ImGui
  hd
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

# The states of usdeed/core/context. usdeedCore exports nothing: the test
# compiles their sources again.
ed_add_test(testContextStates usdeed_base)
target_sources(testContextStates
  PRIVATE
    context/command.cpp
    context/selection.cpp
    context/stage.cpp
    context/ui.cpp
)
target_include_directories(testContextStates SYSTEM PRIVATE ${PXR_INCLUDE_DIRS})
target_link_libraries(testContextStates PRIVATE usd)
