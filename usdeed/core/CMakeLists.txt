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

  # command/activate.cpp
  # command/cylinder.cpp
  # command/echo.cpp
  # command/newstage.cpp
  # command/redo.cpp
  # command/select.cpp
  # command/select.h
  # command/undo.cpp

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
  context/ui.cpp
)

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
