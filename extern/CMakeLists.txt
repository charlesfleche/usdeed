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
#
# The OpenGL backend, with its GLSL 4.60 (usdeed/core/system/ui.cpp), does not
# block a port: macOS will use the Metal backend of ImGui, Windows the DirectX
# one. Linux should eventually use Vulkan.
add_library(ImGui
    STATIC

    ${IMGUI_SOURCE_DIR}/imgui.cpp
    ${IMGUI_SOURCE_DIR}/imgui.h
    ${IMGUI_SOURCE_DIR}/imgui_draw.cpp
    ${IMGUI_SOURCE_DIR}/imgui_tables.cpp
    ${IMGUI_SOURCE_DIR}/imgui_widgets.cpp
    # InputText() with a std::string.
    ${IMGUI_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
    ${IMGUI_SOURCE_DIR}/misc/cpp/imgui_stdlib.h

    ${IMGUI_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${IMGUI_SOURCE_DIR}/backends/imgui_impl_glfw.h
    ${IMGUI_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
    ${IMGUI_SOURCE_DIR}/backends/imgui_impl_opengl3.h
    ${IMGUI_SOURCE_DIR}/backends/imgui_impl_opengl3_loader.h
)
target_include_directories(ImGui
    SYSTEM PUBLIC
        ${IMGUI_SOURCE_DIR}
        ${IMGUI_SOURCE_DIR}/backends
        ${IMGUI_SOURCE_DIR}/misc/cpp
)
target_link_libraries(ImGui
    OpenGL::GL
    glfw
)

# Changes ImGui: all that includes it sees the same hooks and options.
if (ED_UI_TESTS)
    # The tag of our ImGui version.
    FetchContent_Declare(ImGuiTestEngine-src
        URL https://github.com/ocornut/imgui_test_engine/archive/refs/tags/v1.92.7.tar.gz
        URL_HASH SHA256=3bb2320044854abb479facdde01c38c8af2e0257a630eb4b582b100a4fa60043
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(ImGuiTestEngine-src)
    FetchContent_GetProperties(
      ImGuiTestEngine-src
      SOURCE_DIR TEST_ENGINE_SOURCE_DIR
    )
    set(te ${TEST_ENGINE_SOURCE_DIR}/imgui_test_engine)
    find_package(Threads REQUIRED)
    # In ImGui itself: imgui.cpp and the engine call each other.
    target_sources(ImGui PRIVATE
        ${te}/imgui_capture_tool.cpp
        ${te}/imgui_te_context.cpp
        ${te}/imgui_te_coroutine.cpp
        ${te}/imgui_te_engine.cpp
        ${te}/imgui_te_exporters.cpp
        ${te}/imgui_te_perftool.cpp
        ${te}/imgui_te_ui.cpp
        ${te}/imgui_te_utils.cpp
    )
    target_include_directories(ImGui SYSTEM PUBLIC ${te})
    target_compile_definitions(ImGui PUBLIC
        # It defines IMGUI_ENABLE_TEST_ENGINE and the defaults of the engine.
        IMGUI_USER_CONFIG="imgui_te_imconfig.h"
        IMGUI_TEST_ENGINE_ENABLE_COROUTINE_STDTHREAD_IMPL=1
    )
    target_link_libraries(ImGui Threads::Threads)
endif ()
