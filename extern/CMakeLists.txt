include(FetchContent)

FetchContent_Declare(ImGui-src
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.92.7.tar.gz
    URL_HASH SHA256=b21b14ce1ef6dd4d85fa54f68f8449a9be94f3b453aba7fe4ea2a9764e43a5ef
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(ImGui-src)
FetchContent_GetProperties(
  ImGui-src
  SOURCE_DIR IMGUI_SOURCE_DIR
)

# TODO: should be statically compiled into a single plugin libEdUi.so
# Other plugins would not link against ImGui directly, just to libEdUi.so
add_library(ImGui
    STATIC

    ${IMGUI_SOURCE_DIR}/imgui.cpp
    ${IMGUI_SOURCE_DIR}/imgui.h
    ${IMGUI_SOURCE_DIR}/imgui_draw.cpp
    ${IMGUI_SOURCE_DIR}/imgui_tables.cpp
    ${IMGUI_SOURCE_DIR}/imgui_widgets.cpp

    ${IMGUI_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${IMGUI_SOURCE_DIR}/backends/imgui_impl_glfw.h
    ${IMGUI_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
    ${IMGUI_SOURCE_DIR}/backends/imgui_impl_opengl3.h
    ${IMGUI_SOURCE_DIR}/backends/imgui_impl_opengl3_loader.h
)
target_compile_options(ImGui
  PUBLIC
  -Wno-old-style-cast
  -Wno-useless-cast
  -Wno-switch-default
  -Wno-double-promotion
  -Wno-suggest-attribute=format
)
target_include_directories(ImGui
    PUBLIC
        ${IMGUI_SOURCE_DIR}
        ${IMGUI_SOURCE_DIR}/backends
)
target_link_libraries(ImGui
    OpenGL::GL
    glfw
)
